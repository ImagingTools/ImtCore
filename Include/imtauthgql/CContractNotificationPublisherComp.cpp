// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthgql/CContractNotificationPublisherComp.h>


// Qt includes
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>

// ImtCore includes
#include <imtauth/TenantEvents.h>
#include <imtauthgql/ContractNotificationPlan.h>
#include <imtauthgql/TenantNotifications.h>
#include <imtgql/CGqlRequest.h>
#include <imtgql/IGqlContext.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/Contracts.h>


namespace imtauthgql
{


namespace
{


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
	// A session hears of the contracts of its own organization only, whatever its permissions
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
}


void CContractNotificationPublisherComp::OnComponentDestroyed()
{
	BaseClass2::UnregisterAllModels();

	BaseClass::OnComponentDestroyed();
}


// reimplemented (imod::CMultiModelDispatcherBase)

void CContractNotificationPublisherComp::OnModelChanged(int /*modelId*/, const istd::IChangeable::ChangeSet& changeSet)
{
	for (const QVariantMap& event : imtauth::TenantEvent::GetEvents(changeSet)){
		const QByteArray productId = event.value(imtauth::TenantEvent::s_productId).toByteArray();
		const QByteArray contractId = event.value(imtauth::TenantEvent::s_contractId).toByteArray();
		if (contractId.isEmpty()){
			continue;
		}

		if (event.value(imtauth::TenantEvent::s_type).toString() == imtauth::TenantEvent::s_contractChanged){
			PushChange(
						contractId, productId,
						ToTenantIds(event.value(imtauth::TenantEvent::s_recipientTenantIds)),
						event.value(imtauth::TenantEvent::s_userId).toByteArray(),
						event.value(imtauth::TenantEvent::s_userName).toString());
			PushChangeToProductServers(contractId, productId);

			continue;
		}

		if (!m_notificationSenderCompPtr.IsValid()){
			continue;
		}

		imtauth::IContractInfoUniquePtr contractPtr = m_contractProviderCompPtr->GetContract(contractId);
		if (!contractPtr.IsValid()){
			SendErrorMessage(0, QStringLiteral("The contract '%1' could not be read: its parties are not told").arg(QString::fromUtf8(contractId)), "CContractNotificationPublisherComp");

			continue;
		}

		const QString type = event.value(imtauth::TenantEvent::s_type).toString();
		if (type == imtauth::TenantEvent::s_contractTermsOffered || type == imtauth::TenantEvent::s_contractTermsAnswered){
			NotifyMembers(event, *contractPtr);

			continue;
		}

		Execute(ContractNotificationPlan::CreatePlan(event, *contractPtr), *contractPtr);
	}
}


// private methods

void CContractNotificationPublisherComp::PushChange(const QByteArray& contractId, const QByteArray& productId, const QByteArrayList& tenantIds, const QByteArray& userId, const QString& userName) const
{
	const QByteArray commandId = GetPushCommandId().toUtf8();

	for (const QByteArray& tenantId : tenantIds){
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
		PublishDataFiltered(commandId, data, [tenantId, productId](const imtgql::CGqlRequest& gqlRequest){
			const imtgql::IGqlContext* contextPtr = gqlRequest.GetRequestContext();

			return contextPtr != nullptr && !contextPtr->GetUserId().isEmpty() && contextPtr->GetTenantId() == tenantId && contextPtr->GetProductId() == productId;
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


void CContractNotificationPublisherComp::NotifyMembers(const QVariantMap& event, const imtauth::IContractInfo& contract) const
{
	namespace tn = TenantNotification;

	const QByteArray tenantId = contract.GetInitiatorTenantId();
	const QByteArray groupKeyPrefix = QByteArrayLiteral("contract-terms:") + contract.GetContractId() + ':';
	if (event.value(imtauth::TenantEvent::s_type).toString() == imtauth::TenantEvent::s_contractTermsAnswered){
		const QByteArray userId = event.value(imtauth::TenantEvent::s_userId).toByteArray();
		tn::Withdraw(m_notificationSenderCompPtr.GetPtr(), QByteArray(), groupKeyPrefix + userId, contract.GetProductId());

		return;
	}

	imtnotify::ObjectLinkInfo subject;
	subject.id = contract.GetContractId();
	subject.typeId = QByteArrayLiteral("TenantContract");
	subject.name = contract.GetNumber().isEmpty() ? contract.GetName() : contract.GetNumber() + QStringLiteral(" ") + contract.GetName();

	const imtnotify::ObjectLinkInfo organization = tn::TenantLink(tenantId, FindTenantName(tenantId));
	imtnotify::NotificationArguments arguments;
	arguments.append(imtnotify::NotificationArgument::Object(QByteArrayLiteral("partner"), organization));
	arguments.append(imtnotify::NotificationArgument::Object(QByteArrayLiteral("organization"), organization));

	// Personal: the user answers from any organization, the link switches to the one of the contract.
	// A user is asked once; a reminder replaces the offer.
	const bool isRepeated = event.value(imtauth::TenantEvent::s_isRepeated).toBool();
	const imtnotify::ObjectLinkInfo actor = tn::RequestUserLink(m_userCollectionCompPtr.GetPtr());
	for (const QString& userIdText : event.value(imtauth::TenantEvent::s_userIds).toStringList()){
		const QByteArray userId = userIdText.toUtf8();
		const QByteArray groupKey = groupKeyPrefix + userId;
		if (isRepeated){
			tn::Withdraw(m_notificationSenderCompPtr.GetPtr(), QByteArray(), groupKey, contract.GetProductId());
		}

		tn::Send(
					m_notificationSenderCompPtr.GetPtr(),
					userId,
					QByteArray(),
					tn::s_contractTermsOffered,
					subject,
					groupKey,
					istd::IInformationProvider::IC_INFO,
					actor,
					arguments,
					contract.GetProductId(),
					groupKey);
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


