// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthgql/CContractNotificationPublisherComp.h>
#include <imtauthgql/GroupContractOfferDelivery.h>

#include <QtCore/QMutexLocker>


// Qt includes
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>

// ImtCore includes
#include <imtauth/TenantEvents.h>
#include <imtauth/ContractState.h>
#include <imtauthgql/ContractNotificationPlan.h>
#include <imtauthgql/TenantNotifications.h>
#include <imtgql/CGqlRequest.h>
#include <imtgql/IGqlContext.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/Contracts.h>


namespace imtauthgql
{


namespace
{


QByteArray TermsOfferKey(const QByteArray& contractId)
{
	return QByteArrayLiteral("contract-terms:") + contractId;
}


QByteArrayList ToTenantIds(const QVariant& value)
{
	QByteArrayList retVal;
	for (const QString& tenantId : value.toStringList()){
		if (!tenantId.isEmpty()){
			retVal.append(tenantId.toUtf8());
		}
	}

	return retVal;
}


} // anonymous namespace


// protected methods

// reimplemented (imtgql::IGqlSubscriberController)

bool CContractNotificationPublisherComp::IsRequestSupported(const imtgql::CGqlRequest& gqlRequest) const
{
	if (gqlRequest.GetCommandId() == sdl::V1_0::imtauth::COnContractsChangedGqlRequest::GetCommandId()){
		return true;
	}

	return BaseClass::IsRequestSupported(gqlRequest);
}


bool CContractNotificationPublisherComp::IsOpenFor(SubscriberKind subscriberKind, const imtgql::CGqlRequest& gqlRequest) const
{
	// Each published change still checks the tenant, product and any group recipients.
	if (subscriberKind == SK_RECIPIENT){
		return m_readPermissionsAttrPtr.GetCount() == 0 && gqlRequest.GetCommandId() == GetPushCommandId().toUtf8();
	}

	return BaseClass::IsOpenFor(subscriberKind, gqlRequest);
}


// reimplemented (icomp::CComponentBase)

void CContractNotificationPublisherComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	if (m_contractModelCompPtr.IsValid()){
		BaseClass2::RegisterModel(m_contractModelCompPtr.GetPtr(), 0);
	}

	if (m_notificationSenderCompPtr.IsValid()){
		QObject::connect(&m_offersCleanupTimer, &QTimer::timeout, &m_offersCleanupTimer, [this](){
			m_offersCleanupTimer.setInterval(15 * 60 * 1000);
			WithdrawEndedOffers();
		});
		m_offersCleanupTimer.start(60 * 1000);
		m_pendingAudienceChanges.insert(QByteArray());
		QObject::connect(&m_offerRetryTimer, &QTimer::timeout, &m_offerRetryTimer, [this](){ RetryAndReconcileOffers(); });
		m_offerRetryTimer.start(1000);
	}
}


void CContractNotificationPublisherComp::OnComponentDestroyed()
{
	m_offerRetryTimer.stop();
	m_offersCleanupTimer.stop();
	BaseClass2::UnregisterAllModels();

	BaseClass::OnComponentDestroyed();
}


// reimplemented (imod::CMultiModelDispatcherBase)

void CContractNotificationPublisherComp::OnModelChanged(int /*modelId*/, const istd::IChangeable::ChangeSet& changeSet)
{
	for (const QVariantMap& event : imtauth::TenantEvent::GetEvents(changeSet)){
		const QString type = event.value(imtauth::TenantEvent::s_type).toString();
		if (type == imtauth::TenantEvent::s_contractAudienceChanged){
			if (m_notificationSenderCompPtr.IsValid()){
				QMutexLocker locker(&m_pendingMutex);
				m_pendingAudienceChanges.insert(event.value(imtauth::TenantEvent::s_tenantId).toByteArray());
			}

			continue;
		}

		const QByteArray productId = event.value(imtauth::TenantEvent::s_productId).toByteArray();
		const QByteArray contractId = event.value(imtauth::TenantEvent::s_contractId).toByteArray();
		if (contractId.isEmpty()){
			continue;
		}

		if (event.value(imtauth::TenantEvent::s_type).toString() == imtauth::TenantEvent::s_contractChanged){
			// The record can already be gone (draft removed); the event carries its audience kind.
			if (event.contains(imtauth::TenantEvent::s_isInternalContract)){
				const bool groupOnly = event.value(imtauth::TenantEvent::s_isInternalContract).toBool();
				const QByteArrayList tenantIds = groupOnly
						? QByteArrayList{event.value(imtauth::TenantEvent::s_contractInitiatorTenantId).toByteArray()}
						: ToTenantIds(event.value(imtauth::TenantEvent::s_recipientTenantIds));
				PushChange(contractId, productId, tenantIds,
							event.value(imtauth::TenantEvent::s_userId).toByteArray(),
							event.value(imtauth::TenantEvent::s_userName).toString(),
							groupOnly, groupOnly ? GroupMemberRecipients(contractId) : QSet<QByteArray>{});
			}

			// This is service-only cache invalidation, not a notification sent to a user inbox.
			PushChangeToProductServers(contractId, productId);

			continue;
		}

		if (!m_notificationSenderCompPtr.IsValid()){
			continue;
		}

		if (type == imtauth::TenantEvent::s_contractTermsOffered || type == imtauth::TenantEvent::s_contractTermsAnswered){
			PendingMemberEvent pending{event, TenantNotification::RequestUserLink(m_userCollectionCompPtr.GetPtr())};
			if (!NotifyMembers(pending)){
				QMutexLocker locker(&m_pendingMutex);
				m_pendingMemberEvents.append(std::move(pending));
			}

			continue;
		}

		imtauth::IContractInfoUniquePtr contractPtr = m_contractProviderCompPtr->GetContract(contractId);
		if (!contractPtr.IsValid()){
			SendErrorMessage(0, QStringLiteral("The contract '%1' could not be read: its parties are not told").arg(QString::fromUtf8(contractId)), "CContractNotificationPublisherComp");

			continue;
		}

		if (imtauth::IsInternalContract(*contractPtr)){
			if (imtauth::ShouldWithdrawGroupContractOffers(*contractPtr, QDateTime::currentDateTimeUtc())){
				TenantNotification::Withdraw(m_notificationSenderCompPtr.GetPtr(), contractPtr->GetInitiatorTenantId(), TermsOfferKey(contractId), productId);
			}

			// The owner/responsible-person plan is for partner organizations, not a group contract.
			continue;
		}

		Execute(ContractNotificationPlan::CreatePlan(event, *contractPtr), *contractPtr);
	}
}


// private methods

QSet<QByteArray> CContractNotificationPublisherComp::GroupMemberRecipients(const QByteArray& contractId) const
{
	imtauth::ContractMembers members;
	if (!m_contractProviderCompPtr->GetContractMembers(contractId, members)){
		return {};
	}

	QSet<QByteArray> recipients;
	for (const imtauth::ContractMember& member : members){
		if (!member.userId.isEmpty()){
			recipients.insert(member.userId);
		}
	}

	return recipients;
}


void CContractNotificationPublisherComp::PushChange(
			const QByteArray& contractId, const QByteArray& productId, const QByteArrayList& tenantIds,
			const QByteArray& userId, const QString& userName, bool groupOnly, const QSet<QByteArray>& memberIds) const
{
	if (groupOnly && memberIds.isEmpty()){
		return;
	}

	const QByteArray commandId = GetPushCommandId().toUtf8();

	for (const QByteArray& tenantId : tenantIds){
		if (tenantId.isEmpty()){
			continue;
		}

		sdl::V1_0::imtauth::CContractNotification notification;
		notification.notificationType = sdl::V1_0::imtauth::EContractNotificationType::ContractChanged;
		notification.contractId = contractId;
		notification.tenantId = tenantId;
		notification.sourceUserId = userId;
		notification.sourceUserName = userName;

		QJsonObject jsonObject;
		if (!notification.WriteToJsonObject(jsonObject)){
			Q_ASSERT(false);

			continue;
		}

		const QByteArray data = QJsonDocument(jsonObject).toJson(QJsonDocument::Compact);
		PublishDataFiltered(commandId, data, [tenantId, productId, groupOnly, memberIds](const imtgql::CGqlRequest& gqlRequest){
			const imtgql::IGqlContext* contextPtr = gqlRequest.GetRequestContext();

			return contextPtr != nullptr && !contextPtr->GetUserId().isEmpty()
						&& contextPtr->GetTenantId() == tenantId && contextPtr->GetProductId() == productId
						&& (!groupOnly || memberIds.contains(contextPtr->GetUserId()));
		});
	}
}


void CContractNotificationPublisherComp::PushChangeToProductServers(const QByteArray& contractId, const QByteArray& productId) const
{
	sdl::V1_0::imtauth::CContractsChangedNotification notification;
	notification.contractId = contractId;
	notification.productId = productId;

	QJsonObject jsonObject;
	if (!notification.WriteToJsonObject(jsonObject)){
		Q_ASSERT(false);

		return;
	}

	// The access by a contract may have changed: the servers of the products drop what they keep for their sessions.
	// The token authenticates the product server; a product header alone proves no identity.
	const QByteArray data = QJsonDocument(jsonObject).toJson(QJsonDocument::Compact);
	PublishDataFiltered(sdl::V1_0::imtauth::COnContractsChangedGqlRequest::GetCommandId(), data, [productId](const imtgql::CGqlRequest& gqlRequest){
		const imtgql::IGqlContext* contextPtr = gqlRequest.GetRequestContext();

		return contextPtr != nullptr && contextPtr->GetProductId() == productId
					&& contextPtr->GetPrincipalKind() == imtgql::IGqlContext::PK_SERVICE;
	});
}


void CContractNotificationPublisherComp::Execute(const ContractNotificationPlan::Plan& plan, const imtauth::IContractInfo& contract) const
{
	namespace tn = TenantNotification;

	for (const ContractNotificationPlan::Withdrawal& withdrawal : plan.withdrawals){
		tn::Withdraw(m_notificationSenderCompPtr.GetPtr(), withdrawal.tenantId, withdrawal.groupKey, contract.GetProductId());
	}

	if (plan.deliveries.isEmpty()){
		return;
	}

	const QString subjectName = contract.GetNumber().isEmpty() ? contract.GetName() : contract.GetNumber() + QStringLiteral(" ") + contract.GetName();
	const imtnotify::ObjectLinkInfo actor = tn::RequestUserLink(m_userCollectionCompPtr.GetPtr());

	for (const ContractNotificationPlan::Delivery& delivery : plan.deliveries){
		imtauth::ITenantInfoUniquePtr tenantPtr = m_tenantManagerCompPtr->GetTenant(delivery.tenantId);
		if (!tenantPtr.IsValid()){
			SendErrorMessage(0, QStringLiteral("The organization '%1' could not be read: it is not told about its contract").arg(QString::fromUtf8(delivery.tenantId)), "CContractNotificationPublisherComp");

			continue;
		}

		imtauth::IContractPartyPrivateInfoUniquePtr privateInfoPtr = m_contractProviderCompPtr->GetPrivateInfo(contract.GetContractId(), delivery.tenantId);
		const QByteArray responsibleUserId = privateInfoPtr.IsValid() ? privateInfoPtr->GetResponsibleUserId() : QByteArray();
		bool isResponsibleMember = false;
		if (!responsibleUserId.isEmpty()){
			imtauth::ITenantMembershipUniquePtr membershipPtr = m_membershipManagerCompPtr->FindMembership(responsibleUserId, delivery.tenantId);
			isResponsibleMember = membershipPtr.IsValid() && membershipPtr->IsActive();
		}

		// An organization that is no party any more only learns the name of the contract
		imtnotify::ObjectLinkInfo subject;
		subject.id = delivery.isSubjectLinked ? contract.GetContractId() : QByteArray();
		subject.typeId = delivery.isSubjectLinked ? QByteArrayLiteral("TenantContract") : QByteArray();
		subject.name = subjectName;

		// The organization the contract is opened in
		imtnotify::NotificationArguments arguments;
		arguments.append(imtnotify::NotificationArgument::Object(QByteArrayLiteral("organization"), tn::TenantLink(delivery.tenantId, tenantPtr->GetTenantName())));
		if (!delivery.partnerTenantId.isEmpty()){
			arguments.append(imtnotify::NotificationArgument::Object(QByteArrayLiteral("partner"), tn::TenantLink(delivery.partnerTenantId, FindTenantName(delivery.partnerTenantId))));
		}

		if (delivery.date.isValid()){
			arguments.append(imtnotify::NotificationArgument::DateTime(QByteArrayLiteral("date"), delivery.date));
		}

		const QByteArrayList userIds = ContractNotificationPlan::SelectRecipients(tenantPtr->GetOwnerId(), responsibleUserId, isResponsibleMember, actor.id);
		for (const QByteArray& userId : userIds){
			tn::Send(m_notificationSenderCompPtr.GetPtr(), userId, delivery.tenantId, delivery.typeId, subject, delivery.groupKey, delivery.severity, actor, arguments, contract.GetProductId());
		}
	}
}


bool CContractNotificationPublisherComp::NotifyMembers(PendingMemberEvent& pending) const
{
	namespace tn = TenantNotification;
	QMutexLocker deliveryLocker(&m_offerDeliveryMutex);

	QVariantMap& event = pending.event;
	const QByteArray contractId = event.value(imtauth::TenantEvent::s_contractId).toByteArray();
	const QByteArray productId = event.value(imtauth::TenantEvent::s_productId).toByteArray();
	imtauth::IContractInfoUniquePtr contractPtr = m_contractProviderCompPtr->GetContract(contractId);
	if (!contractPtr.IsValid()){
		return false;
	}

	const imtauth::IContractInfo& contract = *contractPtr;
	const QByteArray tenantId = contract.GetInitiatorTenantId();
	if (tenantId.isEmpty() || productId.isEmpty() || productId != contract.GetProductId()
				|| !imtauth::IsInternalContract(contract)){
		return true;
	}

	// The users of the list can need the acceptance by their entries, the users of the groups only by the contract
	const bool isAcceptanceRequired = contract.IsPersonalAcceptanceRequired();
	const bool hasAudience = imtauth::FindAudienceParty(contract) >= 0 && m_contractAudienceCompPtr.IsValid();
	if (!isAcceptanceRequired && !hasAudience){
		return true;
	}

	const QByteArray groupKey = TermsOfferKey(contractId);
	imtnotify::INotificationSender::Audience audience;
	audience.productId = productId;
	audience.tenantId = tenantId;

	if (event.value(imtauth::TenantEvent::s_type).toString() == imtauth::TenantEvent::s_contractTermsAnswered){
		const QByteArray userId = event.value(imtauth::TenantEvent::s_userId).toByteArray();
		if (userId.isEmpty()){
			return true;
		}

		audience.userIds = {userId};
		return m_notificationSenderCompPtr->Withdraw(audience, groupKey)
					&& m_notificationSenderCompPtr->Withdraw(audience, groupKey + ':' + userId);
	}

	const auto state = imtauth::ComputeContractState(contract, QDateTime::currentDateTimeUtc()).state;
	if (state != imtauth::CS_SIGNED && state != imtauth::CS_ACTIVE){
		return true;
	}

	imtnotify::ObjectLinkInfo subject;
	subject.id = contractId;
	subject.typeId = QByteArrayLiteral("TenantContract");
	subject.name = contract.GetNumber().isEmpty() ? contract.GetName() : contract.GetNumber() + QStringLiteral(" ") + contract.GetName();

	const imtnotify::ObjectLinkInfo organization = tn::TenantLink(tenantId, FindTenantName(tenantId));
	imtnotify::NotificationArguments arguments;
	arguments.append(imtnotify::NotificationArgument::Object(QByteArrayLiteral("partner"), organization));
	arguments.append(imtnotify::NotificationArgument::Object(QByteArrayLiteral("organization"), organization));

	const bool isRepeated = event.value(imtauth::TenantEvent::s_isRepeated).toBool();
	QStringList recipients = event.value(imtauth::TenantEvent::s_userIds).toStringList();
	const bool complete = RetryGroupContractOfferRecipients(recipients, [&](QSet<QByteArray>& memberIds){
		if (isAcceptanceRequired){
			imtauth::ContractMembers members;
			if (!m_contractProviderCompPtr->GetContractMembers(contractId, members)){
				return false;
			}

			for (const imtauth::ContractMember& member : members){
				memberIds.insert(member.userId);
			}
		}

		// The users of the list of the contract, only the ones the event names: the list can be long
		if (hasAudience){
			QByteArrayList recipientIds;
			for (const QString& recipient : std::as_const(recipients)){
				recipientIds.append(recipient.toUtf8());
			}

			QByteArrayList audienceIds;
			if (!m_contractAudienceCompPtr->FilterAudience(contractId, recipientIds, audienceIds)){
				return false;
			}

			memberIds.unite(QSet<QByteArray>(audienceIds.begin(), audienceIds.end()));
		}

		return true;
	}, [&](const QByteArray& userId){
		imtauth::ContractMemberAnswer answer = imtauth::CMA_PENDING;
		if (!imtauth::ReadMemberAnswer(*m_contractProviderCompPtr, contractId, userId, answer)){
			return false;
		}
		if (answer != imtauth::CMA_PENDING){
			return true;
		}

		if (isRepeated){
			audience.userIds = {userId};
			if (!m_notificationSenderCompPtr->Withdraw(audience, groupKey)
						|| !m_notificationSenderCompPtr->Withdraw(audience, groupKey + ':' + userId)){
				return false;
			}
		}

		return tn::Send(
					m_notificationSenderCompPtr.GetPtr(),
					userId,
					tenantId,
					tn::s_contractTermsOffered,
					subject,
					groupKey,
					istd::IInformationProvider::IC_INFO,
					// Signing for the organization does not count as the signer's personal answer.
					userId == pending.actor.id ? imtnotify::ObjectLinkInfo{} : pending.actor,
					arguments,
					productId,
					groupKey);
	});
	event.insert(imtauth::TenantEvent::s_userIds, recipients);

	return complete;
}


void CContractNotificationPublisherComp::RetryAndReconcileOffers()
{
	QList<PendingMemberEvent> events;
	QSet<QByteArray> tenantIds;
	{
		QMutexLocker locker(&m_pendingMutex);
		events.swap(m_pendingMemberEvents);
		tenantIds.swap(m_pendingAudienceChanges);
	}

	QList<PendingMemberEvent> failed;
	for (PendingMemberEvent& event : events){
		if (!NotifyMembers(event)){
			failed.append(std::move(event));
		}
	}

	if (!tenantIds.isEmpty() && ReconcileOfferAudience(tenantIds)){
		tenantIds.clear();
	}
	if (!failed.isEmpty() || !tenantIds.isEmpty()){
		QMutexLocker locker(&m_pendingMutex);
		m_pendingMemberEvents.append(failed);
		m_pendingAudienceChanges.unite(tenantIds);
	}
}


bool CContractNotificationPublisherComp::ReconcileOfferAudience(const QSet<QByteArray>& tenantIds) const
{
	QMutexLocker deliveryLocker(&m_offerDeliveryMutex);
	bool complete = true;
	const imtauth::ContractInfoList contracts = m_contractProviderCompPtr->GetOpenContracts(&complete);
	const bool all = tenantIds.contains(QByteArray());
	const QDateTime now = QDateTime::currentDateTimeUtc();
	for (const imtauth::IContractInfoSharedPtr& contractPtr : contracts){
		if (!contractPtr.IsValid() || !imtauth::IsInternalContract(*contractPtr)
					|| (!contractPtr->IsPersonalAcceptanceRequired() && imtauth::FindAudienceParty(*contractPtr) < 0)
					|| (!all && !tenantIds.contains(contractPtr->GetInitiatorTenantId()))){
			continue;
		}
		const auto state = imtauth::ComputeContractState(*contractPtr, now).state;
		if (state != imtauth::CS_SIGNED && state != imtauth::CS_ACTIVE){
			continue;
		}

		imtnotify::INotificationSender::Audience retained;
		retained.productId = contractPtr->GetProductId();
		retained.tenantId = contractPtr->GetInitiatorTenantId();

		// The users of the groups answer only a contract that needs the acceptance
		if (contractPtr->IsPersonalAcceptanceRequired()){
			imtauth::ContractMembers members;
			if (!m_contractProviderCompPtr->GetContractMembers(contractPtr->GetContractId(), members)){
				// Incomplete membership must never look like a definite loss of eligibility.
				complete = false;

				continue;
			}

			for (const imtauth::ContractMember& member : members){
				if (!member.userId.isEmpty()){
					retained.userIds.append(member.userId);
				}
			}
		}

		// The users of the list who did not answer keep their offers; a user taken out of the list loses it
		if (!AppendUnansweredAudience(*contractPtr, retained.userIds)){
			complete = false;

			continue;
		}

		complete = m_notificationSenderCompPtr->WithdrawExcept(retained, TermsOfferKey(contractPtr->GetContractId())) && complete;
	}

	return complete;
}


bool CContractNotificationPublisherComp::AppendUnansweredAudience(const imtauth::IContractInfo& contract, QByteArrayList& userIds) const
{
	if (imtauth::FindAudienceParty(contract) < 0 || !m_contractAudienceCompPtr.IsValid()){
		return true;
	}

	constexpr int s_pageSize = imtauth::IContractAudience::s_maxListedUsers;
	QByteArray afterUserId;
	for (;;){
		QByteArrayList pageIds;
		if (!m_contractAudienceCompPtr->GetUnansweredUserIds(contract.GetContractId(), contract.IsPersonalAcceptanceRequired(), afterUserId, s_pageSize, pageIds)){
			return false;
		}

		userIds.append(pageIds);
		if (pageIds.size() < s_pageSize){
			return true;
		}

		afterUserId = pageIds.last();
	}
}


void CContractNotificationPublisherComp::WithdrawEndedOffers()
{
	for (const imtauth::IContractInfoSharedPtr& contractPtr : m_contractProviderCompPtr->GetEndedGroupContracts()){
		const QByteArray contractId = contractPtr->GetContractId();
		if (!m_retiredOfferContracts.contains(contractId)
					&& TenantNotification::Withdraw(m_notificationSenderCompPtr.GetPtr(), contractPtr->GetInitiatorTenantId(), TermsOfferKey(contractId), contractPtr->GetProductId())){
			m_retiredOfferContracts.insert(contractId);
		}
	}
}


QString CContractNotificationPublisherComp::FindTenantName(const QByteArray& tenantId) const
{
	imtauth::ITenantInfoUniquePtr tenantPtr = m_tenantManagerCompPtr->GetTenant(tenantId);

	return tenantPtr.IsValid() ? tenantPtr->GetTenantName() : QString();
}


QString CContractNotificationPublisherComp::GetPushCommandId() const
{
	return (m_commandIdsAttrPtr.IsValid() && m_commandIdsAttrPtr.GetCount() > 0)
				? QString::fromUtf8(m_commandIdsAttrPtr[0])
				: QStringLiteral("OnContractNotification");
}


} // namespace imtauthgql


