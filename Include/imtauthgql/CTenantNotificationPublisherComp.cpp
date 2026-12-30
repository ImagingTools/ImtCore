// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthgql/CTenantNotificationPublisherComp.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/TenantMemberships.h>

// Qt includes
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>

// ImtCore includes
#include <imtauth/IUserInfo.h>
#include <imtauthgql/TenantNotifications.h>
#include <imtgql/CGqlRequest.h>
#include <imtgql/IGqlContext.h>
#include <imtauth/TenantEvents.h>


namespace imtauthgql
{


using NotificationType = sdl::V1_0::imtauth::EMembershipNotificationType;


namespace
{


constexpr int s_cleanupRetryInterval = 60 * 1000;


} // namespace


// protected methods

// reimplemented (imtgql::IGqlSubscriberController)

bool CTenantNotificationPublisherComp::IsRequestSupported(const imtgql::CGqlRequest& gqlRequest) const
{
	if (m_commandIdsAttrPtr.IsValid()){
		QByteArray commandId = m_commandIdsAttrPtr[0];
		if (!commandId.isEmpty() && gqlRequest.GetCommandId() == commandId){
			return true;
		}
	}

	if (gqlRequest.GetCommandId() == sdl::V1_0::imtauth::COnOrganizationMembersChangedGqlRequest::GetCommandId()){
		return true;
	}

	return BaseClass::IsRequestSupported(gqlRequest);
}


bool CTenantNotificationPublisherComp::IsOpenFor(SubscriberKind subscriberKind, const imtgql::CGqlRequest& gqlRequest) const
{
	// Its notifications go to their recipient by its identity: its permissions do not decide them
	if (subscriberKind == SK_RECIPIENT){
		const QByteArray commandId = (m_commandIdsAttrPtr.IsValid() && m_commandIdsAttrPtr.GetCount() > 0)
					? m_commandIdsAttrPtr[0]
					: QByteArrayLiteral("OnMembershipNotification");

		return m_readPermissionsAttrPtr.GetCount() == 0 && gqlRequest.GetCommandId() == commandId;
	}

	return BaseClass::IsOpenFor(subscriberKind, gqlRequest);
}


// reimplemented (icomp::CComponentBase)

void CTenantNotificationPublisherComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	if (m_invitationManagerModelCompPtr.IsValid()){
		RegisterModel(m_invitationManagerModelCompPtr.GetPtr(), 0);
	}

	if (m_tenantManagerModelCompPtr.IsValid()){
		RegisterModel(m_tenantManagerModelCompPtr.GetPtr(), 1);
	}

	if (m_membershipManagerModelCompPtr.IsValid()){
		RegisterModel(m_membershipManagerModelCompPtr.GetPtr(), 2);
	}

	if (m_inboxControllerCompPtr.IsValid()){
		QObject::connect(&m_retryTimer, &QTimer::timeout, [this](){
			RetryMemberCleanups();
		});

		m_retryTimer.start(s_cleanupRetryInterval);
	}
}


void CTenantNotificationPublisherComp::OnComponentDestroyed()
{
	m_retryTimer.stop();

	BaseClass2::UnregisterAllModels();

	BaseClass::OnComponentDestroyed();
}


// reimplemented (imod::CMultiModelDispatcherBase)

void CTenantNotificationPublisherComp::OnModelChanged(int /*modelId*/, const istd::IChangeable::ChangeSet& changeSet)
{
	// The managers name each change, so only the organizations it touched are read
	QSet<QByteArray> changedTenantIds;
	for (const QVariantMap& event : imtauth::TenantEvent::GetEvents(changeSet)){
		const QByteArray tenantId = event.value(imtauth::TenantEvent::s_tenantId).toByteArray();
		const QString type = event.value(imtauth::TenantEvent::s_type).toString();
		if (type == imtauth::TenantEvent::s_tenantRenamed){
			PublishMembersChanged(tenantId, event.value(imtauth::TenantEvent::s_tenantName).toString());
			continue;
		}

		if (type == imtauth::TenantEvent::s_membershipRemoved){
			RemoveMemberNotifications(tenantId, event.value(imtauth::TenantEvent::s_userId).toByteArray());
		}

		for (const Notification& notification : CreateNotifications(event)){
			PublishNotification(notification);
			SendToNotificationCenter(notification);
		}

		changedTenantIds.insert(tenantId);
	}

	for (const QByteArray& tenantId : changedTenantIds){
		PublishMembersChanged(tenantId);
	}
}


// private methods

void CTenantNotificationPublisherComp::RemoveMemberNotifications(const QByteArray& tenantId, const QByteArray& userId)
{
	if (!m_inboxControllerCompPtr.IsValid() || tenantId.isEmpty() || userId.isEmpty()){
		return;
	}

	if (!m_inboxControllerCompPtr->RemoveUserNotifications(tenantId, userId)){
		SendErrorMessage(0, QStringLiteral("The notifications of organization '%1' could not be removed for user '%2', retrying")
					.arg(QString::fromUtf8(tenantId), QString::fromUtf8(userId)),
					"CTenantNotificationPublisherComp");

		QMutexLocker locker(&m_pendingMemberCleanupsMutex);
		m_pendingMemberCleanups.insert(qMakePair(tenantId, userId));
	}
}


void CTenantNotificationPublisherComp::RetryMemberCleanups()
{
	QSet<QPair<QByteArray, QByteArray>> cleanups;
	{
		QMutexLocker locker(&m_pendingMemberCleanupsMutex);
		cleanups.swap(m_pendingMemberCleanups);
	}

	for (const QPair<QByteArray, QByteArray>& cleanup : cleanups){
		// A member who came back keeps the notifications of the new membership
		if (!m_membershipManagerCompPtr->IsMember(cleanup.second, cleanup.first)){
			RemoveMemberNotifications(cleanup.first, cleanup.second);
		}
	}
}


QList<CTenantNotificationPublisherComp::Notification> CTenantNotificationPublisherComp::CreateNotifications(const QVariantMap& event) const
{
	QList<Notification> notifications;

	const QString type = event.value(imtauth::TenantEvent::s_type).toString();
	const QByteArray tenantId = event.value(imtauth::TenantEvent::s_tenantId).toByteArray();
	const QByteArray userId = event.value(imtauth::TenantEvent::s_userId).toByteArray();

	if (type == imtauth::TenantEvent::s_membershipRemoved){
		const QByteArray membershipId = event.value(imtauth::TenantEvent::s_membershipId).toByteArray();
		const QString tenantName = event.value(imtauth::TenantEvent::s_tenantName).toString();
		notifications.append({userId, NotificationType::MembershipRemoved, membershipId, userId, tenantId, QByteArray(), tenantName});

		const QByteArray ownerId = FindTenantOwnerId(tenantId);
		if (!ownerId.isEmpty() && ownerId != userId){
			notifications.append({ownerId, NotificationType::MembershipRemoved, membershipId, userId, tenantId, QByteArray(), tenantName});
		}
	}
	else if (type == imtauth::TenantEvent::s_membershipPermissionsChanged){
		notifications.append({userId, NotificationType::MembershipRoleChanged, event.value(imtauth::TenantEvent::s_membershipId).toByteArray(), userId, tenantId});
	}
	else if (type == imtauth::TenantEvent::s_invitationSent || type == imtauth::TenantEvent::s_invitationStatusChanged){
		const QByteArray invitationId = event.value(imtauth::TenantEvent::s_invitationId).toByteArray();
		const int status = event.value(imtauth::TenantEvent::s_status).toInt();
		if (type == imtauth::TenantEvent::s_invitationSent){
			if (status == imtauth::ITenantInvitation::TIS_PENDING){
				notifications.append({userId, NotificationType::InvitationReceived, invitationId, userId, tenantId,
							event.value(imtauth::TenantEvent::s_invitedByUserId).toByteArray()});
			}
		}
		else if (status == imtauth::ITenantInvitation::TIS_REVOKED){
			notifications.append({userId, NotificationType::InvitationRevoked, invitationId, userId, tenantId});
		}
		else if (status == imtauth::ITenantInvitation::TIS_ACCEPTED || status == imtauth::ITenantInvitation::TIS_REJECTED){
			// The answer goes back to whoever sent the invitation
			QByteArray senderId = event.value(imtauth::TenantEvent::s_invitedByUserId).toByteArray();
			if (senderId.isEmpty()){
				senderId = FindTenantOwnerId(tenantId);
			}

			const NotificationType notificationType = status == imtauth::ITenantInvitation::TIS_ACCEPTED
						? NotificationType::InvitationAccepted
						: NotificationType::InvitationRejected;
			notifications.append({senderId, notificationType, invitationId, userId, tenantId});
			// The other sessions of the invited user no longer show the invitation
			notifications.append({userId, notificationType, invitationId, userId, tenantId});
		}
	}
	else if (type == imtauth::TenantEvent::s_ownershipTransferred){
		const QByteArray previousOwnerId = event.value(imtauth::TenantEvent::s_previousOwnerId).toByteArray();
		const QByteArray ownerId = event.value(imtauth::TenantEvent::s_ownerId).toByteArray();
		if (!previousOwnerId.isEmpty()){
			notifications.append({previousOwnerId, NotificationType::OwnershipTransferred, QByteArray(), ownerId, tenantId});
		}
		if (!ownerId.isEmpty()){
			notifications.append({ownerId, NotificationType::OwnershipTransferred, QByteArray(), ownerId, tenantId});
		}
	}

	return notifications;
}


void CTenantNotificationPublisherComp::SendToNotificationCenter(const Notification& notification) const
{
	namespace tn = TenantNotification;

	imtnotify::INotificationSender* senderPtr = m_notificationSenderCompPtr.GetPtr();
	if (senderPtr == nullptr || notification.targetUserId.isEmpty()){
		return;
	}

	const QString tenantName = notification.tenantName.isEmpty() ? FindTenantName(notification.tenantId) : notification.tenantName;
	const imtnotify::ObjectLinkInfo tenantLink = tn::TenantLink(notification.tenantId, tenantName);
	const bool isAboutTarget = notification.userId == notification.targetUserId;

	// The user is not a member of the organization yet or any more: the notification is personal
	const QByteArray invitationGroupKey = QByteArrayLiteral("invitation:") + notification.membershipId;

	switch (notification.notificationType){
	case NotificationType::InvitationReceived:
		tn::Send(senderPtr, notification.targetUserId, QByteArray(), tn::s_invitationReceived, tenantLink, invitationGroupKey,
					istd::IInformationProvider::IC_INFO, GetUserLink(notification.inviterId));
		break;

	case NotificationType::InvitationRevoked:
		tn::Withdraw(senderPtr, QByteArray(), invitationGroupKey);
		tn::Send(senderPtr, notification.targetUserId, QByteArray(), tn::s_invitationRevoked, tenantLink);
		break;

	case NotificationType::InvitationAccepted:
	case NotificationType::InvitationRejected:
		// The own answer is no news
		if (isAboutTarget){
			break;
		}

		tn::Withdraw(senderPtr, QByteArray(), invitationGroupKey);
		// The invited user answered: the actor
		tn::Send(senderPtr, notification.targetUserId, notification.tenantId,
					notification.notificationType == NotificationType::InvitationAccepted ? tn::s_invitationAccepted : tn::s_invitationRejected,
					tenantLink, QByteArray(), istd::IInformationProvider::IC_INFO, GetUserLink(notification.userId));
		break;

	case NotificationType::OwnershipTransferred:
		tn::Send(senderPtr, notification.targetUserId, notification.tenantId,
					isAboutTarget ? tn::s_ownershipReceived : tn::s_ownershipTransferred,
					tenantLink, QByteArray(), istd::IInformationProvider::IC_INFO, GetRequestUserLink(),
					{imtnotify::NotificationArgument::Object(QByteArrayLiteral("member"), GetUserLink(notification.userId))});
		break;

	case NotificationType::MembershipRoleChanged:
		tn::Send(senderPtr, notification.targetUserId, notification.tenantId, tn::s_membershipPermissionsChanged, tenantLink);
		break;

	case NotificationType::MembershipRemoved:
		if (isAboutTarget){
			tn::Send(senderPtr, notification.targetUserId, QByteArray(), tn::s_membershipEnded, tenantLink, QByteArray(), istd::IInformationProvider::IC_WARNING,
						GetRequestUserLink());
		}
		else{
			tn::Send(senderPtr, notification.targetUserId, notification.tenantId, tn::s_memberLeft, tenantLink, QByteArray(),
						istd::IInformationProvider::IC_INFO, GetRequestUserLink(),
						{imtnotify::NotificationArgument::Object(QByteArrayLiteral("member"), GetUserLink(notification.userId))});
		}
		break;
	}
}


imtnotify::ObjectLinkInfo CTenantNotificationPublisherComp::GetRequestUserLink() const
{
	return TenantNotification::RequestUserLink(m_userCollectionCompPtr.GetPtr());
}


imtnotify::ObjectLinkInfo CTenantNotificationPublisherComp::GetUserLink(const QByteArray& userId) const
{
	return userId.isEmpty()
				? imtnotify::ObjectLinkInfo()
				: TenantNotification::UserLink(userId, TenantNotification::FindUserName(m_userCollectionCompPtr.GetPtr(), userId));
}


QByteArray CTenantNotificationPublisherComp::FindTenantOwnerId(const QByteArray& tenantId) const
{
	if (!m_tenantManagerCompPtr.IsValid() || tenantId.isEmpty()){
		return QByteArray();
	}

	imtauth::ITenantInfoUniquePtr tenantPtr = m_tenantManagerCompPtr->GetTenant(tenantId);

	return tenantPtr.IsValid() ? tenantPtr->GetOwnerId() : QByteArray();
}


void CTenantNotificationPublisherComp::PublishNotification(const Notification& notification) const
{
	if (notification.targetUserId.isEmpty()){
		return;
	}

	sdl::V1_0::imtauth::CMembershipNotification sdlNotification;
	sdlNotification.notificationType = notification.notificationType;
	sdlNotification.membershipId = notification.membershipId;
	sdlNotification.userId = notification.userId;
	sdlNotification.tenantId = notification.tenantId;
	sdlNotification.tenantName = notification.tenantName.isEmpty() ? FindTenantName(notification.tenantId) : notification.tenantName;
	sdlNotification.role = QByteArray();

	QJsonObject jsonObject;
	if (!sdlNotification.WriteToJsonObject(jsonObject)){
		Q_ASSERT(false);
		return;
	}

	const QByteArray data = QJsonDocument(jsonObject).toJson(QJsonDocument::Compact);

	const QByteArray commandId = m_commandIdsAttrPtr.IsValid() && m_commandIdsAttrPtr.GetCount() > 0
			? m_commandIdsAttrPtr[0]
			: QByteArrayLiteral("OnMembershipNotification");

	const QByteArray targetUserId = notification.targetUserId;
	PublishDataFiltered(commandId, data, [targetUserId](const imtgql::CGqlRequest& gqlRequest) -> bool {
		const imtgql::IGqlContext* contextPtr = gqlRequest.GetRequestContext();
		return contextPtr != nullptr && contextPtr->GetUserId() == targetUserId;
	});
}


void CTenantNotificationPublisherComp::PublishMembersChanged(const QByteArray& tenantId, const QString& newTenantName) const
{
	if (tenantId.isEmpty()){
		return;
	}

	sdl::V1_0::imtauth::COrganizationMembersNotification sdlNotification;
	sdlNotification.tenantId = tenantId;
	if (!newTenantName.isEmpty()){
		sdlNotification.tenantName = newTenantName;
	}

	QJsonObject jsonObject;
	if (!sdlNotification.WriteToJsonObject(jsonObject)){
		Q_ASSERT(false);
		return;
	}

	const QByteArray data = QJsonDocument(jsonObject).toJson(QJsonDocument::Compact);

	// An organization is edited only from inside it
	PublishDataFiltered(sdl::V1_0::imtauth::COnOrganizationMembersChangedGqlRequest::GetCommandId(), data, [tenantId](const imtgql::CGqlRequest& gqlRequest) -> bool {
		const imtgql::IGqlContext* contextPtr = gqlRequest.GetRequestContext();
		return contextPtr != nullptr && contextPtr->GetTenantId() == tenantId;
	});
}


QString CTenantNotificationPublisherComp::FindTenantName(const QByteArray& tenantId) const
{
	if (!m_tenantManagerCompPtr.IsValid() || tenantId.isEmpty()){
		return QString();
	}

	imtauth::ITenantInfoUniquePtr tenantPtr = m_tenantManagerCompPtr->GetTenant(tenantId);

	return tenantPtr.IsValid() ? tenantPtr->GetTenantName() : QString();
}


} // namespace imtauthgql

