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
#include <imtauthgql/TenantAccess.h>
#include <imtauthgql/TenantNotifications.h>
#include <imtgql/CGqlRequest.h>
#include <imtgql/IGqlContext.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/Contracts.h>


namespace imtauthgql
{


namespace
{


/// Contracts whose offers are reconciled in one round of the timer: each costs a few queries
constexpr int s_reconciledContractsPerRound	= 100;
constexpr int s_changedUsersPerRound		= 500;

/// Offers stored together: the inbox writes them in a few statements instead of a transaction each
constexpr int s_offersPerDelivery = 1000;


QByteArray TermsOfferKey(const QByteArray& contractId)
{
	return QByteArrayLiteral("contract-terms:") + contractId;
}


// The answers of the users to one contract are counted in one notification of each kind
QByteArray TermsAnswerKey(const QByteArray& contractId, bool isAccepted)
{
	return (isAccepted ? QByteArrayLiteral("contract-terms-accepted:") : QByteArrayLiteral("contract-terms-refused:")) + contractId;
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
			// The rest of the ended contracts comes in the next second, not in 15 minutes
			m_offersCleanupTimer.setInterval(WithdrawEndedOffers() ? 15 * 60 * 1000 : 1000);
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
	// The servers of a product drop all the access they keep: once for a change of many contracts
	QHash<QByteArray, QByteArray> changedProducts;
	QList<QVariantMap> contractChanges;

	for (const QVariantMap& event : imtauth::TenantEvent::GetEvents(changeSet)){
		const QString type = event.value(imtauth::TenantEvent::s_type).toString();
		if (type == imtauth::TenantEvent::s_contractAudienceChanged){
			if (m_notificationSenderCompPtr.IsValid()){
				QMutexLocker locker(&m_pendingMutex);
				// The list of one contract or some users changed: only their offers are reconciled, not every contract of the organization
				const QByteArray contractId = event.value(imtauth::TenantEvent::s_contractId).toByteArray();
				const QByteArray tenantId = event.value(imtauth::TenantEvent::s_tenantId).toByteArray();
				const QStringList userIds = event.value(imtauth::TenantEvent::s_userIds).toStringList();
				if (!contractId.isEmpty()){
					m_pendingAudienceContracts.insert(contractId);
				}
				else if (tenantId.isEmpty() && !userIds.isEmpty()){
					for (const QString& userId : userIds){
						m_pendingAudienceUsers.insert(userId.toUtf8());
					}
				}
				else{
					m_pendingAudienceChanges.insert(tenantId);
				}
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
				contractChanges.append(event);
			}

			changedProducts.insert(productId, contractId);

			continue;
		}

		if (!m_notificationSenderCompPtr.IsValid()){
			continue;
		}

		if (type == imtauth::TenantEvent::s_contractTermsOffered || type == imtauth::TenantEvent::s_contractTermsAnswered
					|| type == imtauth::TenantEvent::s_contractAudienceRemoved || type == imtauth::TenantEvent::s_contractAudienceIncluded){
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

		// The documents a user of the list gives the organization of a contract with people, and the answers of the
		// organization, are told like those between organizations
		if (ContractNotificationPlan::IsDocumentShareEvent(type)){
			Execute(ContractNotificationPlan::CreatePlan(event, *contractPtr), *contractPtr);

			continue;
		}

		if (imtauth::IsInternalContract(*contractPtr)){
			if (imtauth::ShouldWithdrawGroupContractOffers(*contractPtr, QDateTime::currentDateTimeUtc())){
				TenantNotification::Withdraw(m_notificationSenderCompPtr.GetPtr(), contractPtr->GetInitiatorTenantId(), TermsOfferKey(contractId), productId);
			}

			// The users of the list learn that the contract ends, and that a notice was revoked
			if (type == imtauth::TenantEvent::s_contractNoticeGiven || type == imtauth::TenantEvent::s_contractNoticeRevoked
						|| type == imtauth::TenantEvent::s_contractWithdrawn){
				PendingMemberEvent pending{event, TenantNotification::RequestUserLink(m_userCollectionCompPtr.GetPtr())};
				if (!NotifyMembers(pending)){
					QMutexLocker locker(&m_pendingMutex);
					m_pendingMemberEvents.append(std::move(pending));
				}
			}

			// The owner/responsible-person plan is for partner organizations, not a group contract.
			continue;
		}

		Execute(ContractNotificationPlan::CreatePlan(event, *contractPtr), *contractPtr);
	}

	PushChanges(contractChanges);

	// This is service-only cache invalidation, not a notification sent to a user inbox.
	for (auto iter = changedProducts.cbegin(); iter != changedProducts.cend(); ++iter){
		PushChangeToProductServers(iter.value(), iter.key());
	}
}


// private methods

void CContractNotificationPublisherComp::PushChanges(const QList<QVariantMap>& events) const
{
	if (events.isEmpty()){
		return;
	}

	// The organization, empty for the personal space, and the product a subscriber works in
	typedef QPair<QByteArray, QByteArray> Space;

	struct Message
	{
		QByteArray data;
		bool isForAll = false;
		QSet<QByteArray> userIds;
	};

	const auto getSpace = [](const imtgql::IGqlContext& context){
		return Space(context.GetTenantId(), context.GetProductId());
	};

	const QByteArray commandId = GetPushCommandId().toUtf8();

	// The users of the groups are looked up among the connected ones: a group can have tens of thousands of users, few are connected
	QHash<Space, QSet<QByteArray>> connectedIds;
	for (const QVariantMap& event : events){
		if (event.value(imtauth::TenantEvent::s_isInternalContract).toBool()){
			const QByteArray productId = event.value(imtauth::TenantEvent::s_productId).toByteArray();
			connectedIds.insert(Space(event.value(imtauth::TenantEvent::s_contractInitiatorTenantId).toByteArray(), productId), {});
			connectedIds.insert(Space(QByteArray(), productId), {});
		}
	}

	if (!connectedIds.isEmpty()){
		GetSubscriberUserIds(commandId, [&](const imtgql::CGqlRequest& gqlRequest){
			const imtgql::IGqlContext* contextPtr = gqlRequest.GetRequestContext();
			if (contextPtr != nullptr && !contextPtr->GetUserId().isEmpty()){
				const auto it = connectedIds.find(getSpace(*contextPtr));
				if (it != connectedIds.end()){
					it->insert(contextPtr->GetUserId());
				}
			}

			return false;
		});
	}

	QHash<Space, QList<Message>> messages;
	for (const QVariantMap& event : events){
		const QByteArray productId = event.value(imtauth::TenantEvent::s_productId).toByteArray();
		const QByteArray contractId = event.value(imtauth::TenantEvent::s_contractId).toByteArray();
		const bool isInternal = event.value(imtauth::TenantEvent::s_isInternalContract).toBool();
		const QByteArrayList tenantIds = isInternal
					? QByteArrayList{event.value(imtauth::TenantEvent::s_contractInitiatorTenantId).toByteArray()}
					: ToTenantIds(event.value(imtauth::TenantEvent::s_recipientTenantIds));

		for (const QByteArray& tenantId : tenantIds){
			if (tenantId.isEmpty()){
				continue;
			}

			Message message;
			message.isForAll = !isInternal;

			// The personal space lists the contracts of the user too: only who the contract addresses is told there
			QSet<QByteArray> addressedIds;
			if (isInternal){
				const QSet<QByteArray> memberIds = connectedIds.value(Space(tenantId, productId));
				const QByteArrayList candidateIds = (memberIds + connectedIds.value(Space(QByteArray(), productId))).values();
				if (candidateIds.isEmpty()){
					continue;
				}

				QByteArrayList foundIds;
				if (m_contractProviderCompPtr->FilterContractMembers(contractId, candidateIds, foundIds)){
					addressedIds = QSet<QByteArray>(foundIds.cbegin(), foundIds.cend());
				}

				if (m_contractAudienceCompPtr.IsValid() && m_contractAudienceCompPtr->FilterAudience(contractId, candidateIds, foundIds)){
					addressedIds.unite(QSet<QByteArray>(foundIds.cbegin(), foundIds.cend()));
				}

				// Who may see the contracts of the organization follows the answers of the users, in a group of the contract or not
				message.userIds = addressedIds;
				const QByteArrayList otherIds = (memberIds - addressedIds).values();
				if (!otherIds.isEmpty()){
					message.userIds.unite(FilterUsersHolding(*m_tenantManagerCompPtr, m_membershipManagerCompPtr.GetPtr(), otherIds, tenantId, {s_viewContractsPermission}));
				}

				if (message.userIds.isEmpty()){
					continue;
				}
			}

			sdl::V1_0::imtauth::CContractNotification notification;
			notification.notificationType = sdl::V1_0::imtauth::EContractNotificationType::ContractChanged;
			notification.contractId = contractId;
			notification.tenantId = tenantId;
			notification.sourceUserId = event.value(imtauth::TenantEvent::s_userId).toByteArray();
			notification.sourceUserName = event.value(imtauth::TenantEvent::s_userName).toString();

			QJsonObject jsonObject;
			if (!notification.WriteToJsonObject(jsonObject)){
				Q_ASSERT(false);

				continue;
			}

			message.data = QJsonDocument(jsonObject).toJson(QJsonDocument::Compact);
			messages[Space(tenantId, productId)].append(message);
			if (!addressedIds.isEmpty()){
				message.userIds = addressedIds;
				messages[Space(QByteArray(), productId)].append(message);
			}
		}
	}

	if (messages.isEmpty()){
		return;
	}

	PublishSelectedData(commandId, [&](const imtgql::CGqlRequest& gqlRequest){
		QByteArrayList retVal;
		const imtgql::IGqlContext* contextPtr = gqlRequest.GetRequestContext();
		if (contextPtr == nullptr || contextPtr->GetUserId().isEmpty()){
			return retVal;
		}

		const auto it = messages.constFind(getSpace(*contextPtr));
		if (it != messages.cend()){
			for (const Message& message : *it){
				if (message.isForAll || message.userIds.contains(contextPtr->GetUserId())){
					retVal.append(message.data);
				}
			}
		}

		return retVal;
	});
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
		// A user of the list of a contract with people acted: named as a user, not as an organization
		const imtnotify::ObjectLinkInfo partner = delivery.isPartnerUser
					? tn::UserLink(delivery.partnerTenantId, tn::FindUserName(m_userCollectionCompPtr.GetPtr(), delivery.partnerTenantId))
					: tn::TenantLink(delivery.partnerTenantId, FindTenantName(delivery.partnerTenantId));

		// A user of the list learns it in its personal inbox, where it opens its contracts; Puma checked that it is in
		// the list before it stored the event
		if (delivery.isUserRecipient){
			if (delivery.tenantId == actor.id){
				continue;
			}

			imtnotify::ObjectLinkInfo subject;
			subject.id = contract.GetContractId();
			subject.typeId = QByteArrayLiteral("UserContract");
			subject.name = subjectName;

			imtnotify::NotificationArguments arguments;
			if (!delivery.partnerTenantId.isEmpty()){
				arguments.append(imtnotify::NotificationArgument::Object(QByteArrayLiteral("partner"), partner));
			}

			tn::Send(m_notificationSenderCompPtr.GetPtr(), delivery.tenantId, QByteArray(), delivery.typeId, subject, delivery.groupKey, delivery.severity, actor, arguments, contract.GetProductId());

			continue;
		}

		imtauth::ITenantInfoUniquePtr tenantPtr = m_tenantManagerCompPtr->GetTenant(delivery.tenantId);
		if (!tenantPtr.IsValid()){
			SendErrorMessage(0, QStringLiteral("The organization '%1' could not be read: it is not told about its contract").arg(QString::fromUtf8(delivery.tenantId)), "CContractNotificationPublisherComp");

			continue;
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
			arguments.append(imtnotify::NotificationArgument::Object(QByteArrayLiteral("partner"), partner));
		}

		if (delivery.date.isValid()){
			arguments.append(imtnotify::NotificationArgument::DateTime(QByteArrayLiteral("date"), delivery.date));
		}

		const QByteArrayList userIds = SelectOrganizationRecipients(contract.GetContractId(), delivery.tenantId, tenantPtr->GetOwnerId(), actor.id);
		for (const QByteArray& userId : userIds){
			tn::Send(m_notificationSenderCompPtr.GetPtr(), userId, delivery.tenantId, delivery.typeId, subject, delivery.groupKey, delivery.severity, actor, arguments, contract.GetProductId());
		}
	}
}


QByteArrayList CContractNotificationPublisherComp::SelectOrganizationRecipients(
			const QByteArray& contractId,
			const QByteArray& tenantId,
			const QByteArray& ownerId,
			const QByteArray& actorId) const
{
	imtauth::IContractPartyPrivateInfoUniquePtr privateInfoPtr = m_contractProviderCompPtr->GetPrivateInfo(contractId, tenantId);
	const QByteArray responsibleUserId = privateInfoPtr.IsValid() ? privateInfoPtr->GetResponsibleUserId() : QByteArray();
	bool isResponsibleMember = false;
	if (!responsibleUserId.isEmpty()){
		imtauth::ITenantMembershipUniquePtr membershipPtr = m_membershipManagerCompPtr->FindMembership(responsibleUserId, tenantId);
		isResponsibleMember = membershipPtr.IsValid() && membershipPtr->IsActive();
	}

	return ContractNotificationPlan::SelectRecipients(ownerId, responsibleUserId, isResponsibleMember, actorId);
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
	const bool hasAudience = imtauth::FindAudienceParty(contract) >= 0;
	const QString type = event.value(imtauth::TenantEvent::s_type).toString();
	if (hasAudience && type != imtauth::TenantEvent::s_contractTermsOffered && type != imtauth::TenantEvent::s_contractTermsAnswered){
		return NotifyAudience(pending, contract);
	}

	// A revoked notice is told the users of the list only: the members of the groups are offered no terms for it
	if (type == imtauth::TenantEvent::s_contractNoticeRevoked){
		return true;
	}

	if (!isAcceptanceRequired && !hasAudience){
		return true;
	}

	const QByteArray groupKey = TermsOfferKey(contractId);
	imtnotify::INotificationSender::Audience audience;
	audience.productId = productId;

	if (event.value(imtauth::TenantEvent::s_type).toString() == imtauth::TenantEvent::s_contractTermsAnswered){
		const QByteArray userId = event.value(imtauth::TenantEvent::s_userId).toByteArray();
		if (userId.isEmpty()){
			return true;
		}

		// The offer is in the inbox of the organization for a user of a group, in the personal one for a user of the list
		audience.userIds = {userId};
		for (const QByteArray& scopeTenantId : {tenantId, QByteArray()}){
			audience.tenantId = scopeTenantId;
			if (!m_notificationSenderCompPtr->Withdraw(audience, groupKey)
						|| !m_notificationSenderCompPtr->Withdraw(audience, groupKey + ':' + userId)){
				return false;
			}
		}

		// The organization is told the answers of its list, not of the members of its groups
		if (!hasAudience){
			return true;
		}

		bool isListed = false;
		int acceptanceRequired = 0;
		if (!m_contractAudienceCompPtr->FindEntry(contractId, userId, isListed, acceptanceRequired)){
			return false;
		}

		return isListed ? NotifyAnswer(pending, contract) : true;
	}

	const auto state = imtauth::ComputeContractState(contract, QDateTime::currentDateTimeUtc()).state;
	if (state != imtauth::CS_SIGNED && state != imtauth::CS_ACTIVE){
		return true;
	}

	// The user answers the contract as its own, wherever it works
	imtnotify::ObjectLinkInfo subject;
	subject.id = contractId;
	subject.typeId = QByteArrayLiteral("UserContract");
	subject.name = contract.GetNumber().isEmpty() ? contract.GetName() : contract.GetNumber() + QStringLiteral(" ") + contract.GetName();

	// "organization" makes the client switch to it: only the offers in its inbox name it, a personal one is opened anywhere
	const imtnotify::ObjectLinkInfo organization = tn::TenantLink(tenantId, FindTenantName(tenantId));
	imtnotify::NotificationArguments personalArguments;
	personalArguments.append(imtnotify::NotificationArgument::Object(QByteArrayLiteral("partner"), organization));
	imtnotify::NotificationArguments organizationArguments = personalArguments;
	organizationArguments.append(imtnotify::NotificationArgument::Object(QByteArrayLiteral("organization"), organization));

	const bool isRepeated = event.value(imtauth::TenantEvent::s_isRepeated).toBool();
	QStringList recipients = event.value(imtauth::TenantEvent::s_userIds).toStringList();
	// The users of the list: they need not work in the organization and answer from wherever they work
	QSet<QByteArray> listedUserIds;
	// The users who answered are read once a round; an answer given meanwhile withdraws the offer after this delivery
	QSet<QByteArray> answeredIds;
	const bool complete = RetryGroupContractOfferRecipientPortions(recipients, s_offersPerDelivery, [&](QSet<QByteArray>& memberIds){
		// Only the users the event names are looked up: the groups and the list can have tens of thousands of users
		QByteArrayList recipientIds;
		for (const QString& recipient : std::as_const(recipients)){
			recipientIds.append(recipient.toUtf8());
		}

		if (isAcceptanceRequired){
			QByteArrayList groupMemberIds;
			if (!m_contractProviderCompPtr->FilterContractMembers(contractId, recipientIds, groupMemberIds)){
				return false;
			}

			memberIds.unite(QSet<QByteArray>(groupMemberIds.cbegin(), groupMemberIds.cend()));
		}

		if (hasAudience){
			QByteArrayList audienceIds;
			if (!m_contractAudienceCompPtr->FilterAudience(contractId, recipientIds, audienceIds)){
				return false;
			}

			listedUserIds = QSet<QByteArray>(audienceIds.begin(), audienceIds.end());
			memberIds.unite(listedUserIds);
		}

		bool isRead = false;
		const imtauth::ContractMemberAcceptanceList acceptances = m_contractProviderCompPtr->GetMemberAcceptances(contractId, recipientIds, &isRead);
		if (!isRead){
			return false;
		}

		answeredIds.clear();
		for (const imtauth::IContractMemberAcceptanceSharedPtr& acceptancePtr : acceptances){
			if (acceptancePtr.IsValid()){
				answeredIds.insert(acceptancePtr->GetUserId());
			}
		}

		return true;
	}, [&](const QByteArrayList& portion){
		// A personal notification is seen in every space, one of the organization only in it
		QByteArrayList personalIds;
		QByteArrayList organizationIds;
		for (const QByteArray& userId : portion){
			if (!answeredIds.contains(userId)){
				(listedUserIds.contains(userId) ? personalIds : organizationIds).append(userId);
			}
		}

		for (const QByteArray& scopeTenantId : {QByteArray(), tenantId}){
			const QByteArrayList& userIds = scopeTenantId.isEmpty() ? personalIds : organizationIds;
			if (userIds.isEmpty()){
				continue;
			}

			audience.tenantId = scopeTenantId;
			const imtnotify::NotificationArguments& arguments = scopeTenantId.isEmpty() ? personalArguments : organizationArguments;
			if (isRepeated){
				audience.userIds = userIds;
				if (!m_notificationSenderCompPtr->Withdraw(audience, groupKey)){
					return false;
				}

				for (const QByteArray& userId : userIds){
					audience.userIds = {userId};
					if (!m_notificationSenderCompPtr->Withdraw(audience, groupKey + ':' + userId)){
						return false;
					}
				}
			}

			// Signing for the organization does not count as the signer's personal answer: the signer gets the offer too
			QByteArrayList othersIds = userIds;
			const bool hasActor = othersIds.removeAll(pending.actor.id) > 0;
			if (!tn::SendToUsers(m_notificationSenderCompPtr.GetPtr(), othersIds, scopeTenantId, tn::s_contractTermsOffered, subject,
						groupKey, istd::IInformationProvider::IC_INFO, pending.actor, arguments, productId, groupKey)){
				return false;
			}

			if (hasActor && !tn::Send(m_notificationSenderCompPtr.GetPtr(), pending.actor.id, scopeTenantId, tn::s_contractTermsOffered, subject,
						groupKey, istd::IInformationProvider::IC_INFO, imtnotify::ObjectLinkInfo{}, arguments, productId, groupKey)){
				return false;
			}
		}

		return true;
	});
	event.insert(imtauth::TenantEvent::s_userIds, recipients);

	return complete;
}


bool CContractNotificationPublisherComp::NotifyAnswer(const PendingMemberEvent& pending, const imtauth::IContractInfo& contract) const
{
	namespace tn = TenantNotification;

	const QByteArray tenantId = contract.GetInitiatorTenantId();
	imtauth::ITenantInfoUniquePtr tenantPtr = m_tenantManagerCompPtr->GetTenant(tenantId);
	if (!tenantPtr.IsValid()){
		return false;
	}

	const bool isAccepted = pending.event.value(imtauth::TenantEvent::s_isAccepted).toBool();

	imtnotify::ObjectLinkInfo subject;
	subject.id = contract.GetContractId();
	subject.typeId = QByteArrayLiteral("TenantContract");
	subject.name = contract.GetNumber().isEmpty() ? contract.GetName() : contract.GetNumber() + QStringLiteral(" ") + contract.GetName();

	imtnotify::NotificationArguments arguments;
	arguments.append(imtnotify::NotificationArgument::Object(QByteArrayLiteral("organization"), tn::TenantLink(tenantId, tenantPtr->GetTenantName())));

	const QByteArrayList userIds = SelectOrganizationRecipients(contract.GetContractId(), tenantId, tenantPtr->GetOwnerId(), pending.actor.id);

	return tn::SendToUsers(m_notificationSenderCompPtr.GetPtr(), userIds, tenantId, isAccepted ? tn::s_contractTermsAccepted : tn::s_contractTermsRefused,
				subject, TermsAnswerKey(contract.GetContractId(), isAccepted),
				isAccepted ? istd::IInformationProvider::IC_INFO : istd::IInformationProvider::IC_WARNING,
				pending.actor, arguments, contract.GetProductId());
}


bool CContractNotificationPublisherComp::NotifyAudience(PendingMemberEvent& pending, const imtauth::IContractInfo& contract) const
{
	namespace tn = TenantNotification;

	QVariantMap& event = pending.event;
	const QString type = event.value(imtauth::TenantEvent::s_type).toString();
	const QByteArray contractId = contract.GetContractId();
	const QByteArray tenantId = contract.GetInitiatorTenantId();
	const bool isRemoved = type == imtauth::TenantEvent::s_contractAudienceRemoved;
	const bool isIncluded = type == imtauth::TenantEvent::s_contractAudienceIncluded;
	const bool isNotice = type == imtauth::TenantEvent::s_contractNoticeGiven;
	const bool isNoticeRevoked = type == imtauth::TenantEvent::s_contractNoticeRevoked;
	if (!isRemoved && !isIncluded && !isNotice && !isNoticeRevoked && type != imtauth::TenantEvent::s_contractWithdrawn){
		return true;
	}

	// Only the users who were asked or bound: the list of a draft was never told
	const auto state = imtauth::ComputeContractState(contract, QDateTime::currentDateTimeUtc()).state;
	if ((isRemoved || isIncluded) && state != imtauth::CS_SIGNED && state != imtauth::CS_ACTIVE){
		return true;
	}

	// The users of an ending contract are read once: every listed user but the ones who refused it
	if (!isRemoved && !isIncluded && !event.contains(imtauth::TenantEvent::s_userIds)){
		constexpr int s_pageSize = imtauth::IContractAudience::s_maxListedUsers;
		QStringList userIds;
		imtauth::ContractAudienceListRequest request;
		request.contractId = contractId;
		request.count = s_pageSize;
		for (;;){
			imtauth::ContractAudiencePage page;
			if (!m_contractAudienceCompPtr->ListAudience(request, page)){
				return false;
			}

			for (const imtauth::ContractAudienceEntry& entry : std::as_const(page.entries)){
				if (entry.answer != imtauth::ContractAudienceEntry::A_DECLINED){
					userIds.append(QString::fromUtf8(entry.userId));
				}
			}

			if (page.entries.size() < s_pageSize){
				break;
			}

			request.offset += s_pageSize;
		}

		event.insert(imtauth::TenantEvent::s_userIds, userIds);
	}

	imtnotify::ObjectLinkInfo subject;
	subject.name = contract.GetNumber().isEmpty() ? contract.GetName() : contract.GetNumber() + QStringLiteral(" ") + contract.GetName();
	if (!isRemoved){
		// A contract that ends stays among the contracts of the user
		subject.id = contractId;
		subject.typeId = QByteArrayLiteral("UserContract");
	}

	// A personal notification names no organization to switch to
	imtnotify::NotificationArguments arguments;
	arguments.append(imtnotify::NotificationArgument::Object(QByteArrayLiteral("partner"), tn::TenantLink(tenantId, FindTenantName(tenantId))));
	QByteArray typeId = isRemoved ? tn::s_contractAudienceRemoved : (isIncluded ? tn::s_contractAudienceIncluded : tn::s_userContractEnded);
	istd::IInformationProvider::InformationCategory severity = isIncluded ? istd::IInformationProvider::IC_INFO : istd::IInformationProvider::IC_WARNING;
	// The notice is told under the key of the notice of the organization: its revocation takes it back
	const QByteArray noticeKey = ContractNotificationPlan::GetNoticeGroupKey(contractId, tenantId);
	QByteArray groupKey;
	if (isNotice){
		const imtauth::IContractInfo::Parties parties = contract.GetParties();
		const int partyIndex = imtauth::FindContractParty(parties, tenantId);
		if (partyIndex >= 0 && parties[partyIndex].withdrawAt.isValid()){
			typeId = tn::s_userContractNoticeGiven;
			groupKey = noticeKey;
			arguments.append(imtnotify::NotificationArgument::DateTime(QByteArrayLiteral("date"), parties[partyIndex].withdrawAt));
		}
	}
	else if (isNoticeRevoked){
		typeId = tn::s_contractNoticeRevoked;
		severity = istd::IInformationProvider::IC_INFO;
	}
	else if (isIncluded){
		// A user told again that a contract binds it keeps one notification of it
		groupKey = QByteArrayLiteral("included:") + contractId;
	}

	QStringList recipients = event.value(imtauth::TenantEvent::s_userIds).toStringList();
	const bool complete = RetryGroupContractOfferRecipientPortions(recipients, s_offersPerDelivery, [&](QSet<QByteArray>& userIds){
		QByteArrayList recipientIds;
		for (const QString& recipient : std::as_const(recipients)){
			recipientIds.append(recipient.toUtf8());
		}

		if (!isRemoved && !isIncluded){
			userIds = QSet<QByteArray>(recipientIds.cbegin(), recipientIds.cend());

			return true;
		}

		// A user listed again meanwhile is not told that it was removed, nor one removed meanwhile that it is bound
		QByteArrayList listedIds;
		if (!m_contractAudienceCompPtr->FilterAudience(contractId, recipientIds, listedIds)){
			return false;
		}

		if (isIncluded){
			userIds = QSet<QByteArray>(listedIds.cbegin(), listedIds.cend());

			return true;
		}

		userIds = QSet<QByteArray>(recipientIds.cbegin(), recipientIds.cend());
		for (const QByteArray& userId : std::as_const(listedIds)){
			userIds.remove(userId);
		}

		return true;
	}, [&](const QByteArrayList& portion){
		// The users no longer read that the contract ends; a former notification that it binds them is replaced
		if (isNoticeRevoked || isIncluded){
			imtnotify::INotificationSender::Audience audience;
			audience.productId = contract.GetProductId();
			audience.userIds = portion;
			if (!m_notificationSenderCompPtr->Withdraw(audience, isIncluded ? groupKey : noticeKey)){
				return false;
			}
		}

		return tn::SendToUsers(m_notificationSenderCompPtr.GetPtr(), portion, QByteArray(), typeId, subject,
					groupKey, severity, pending.actor, arguments, contract.GetProductId());
	});
	event.insert(imtauth::TenantEvent::s_userIds, recipients);

	return complete;
}


void CContractNotificationPublisherComp::RetryAndReconcileOffers()
{
	QList<PendingMemberEvent> events;
	QSet<QByteArray> tenantIds;
	QSet<QByteArray> userIds;
	{
		QMutexLocker locker(&m_pendingMutex);
		events.swap(m_pendingMemberEvents);
		tenantIds.swap(m_pendingAudienceChanges);
		for (auto iter = m_pendingAudienceUsers.begin(); iter != m_pendingAudienceUsers.end() && userIds.size() < s_changedUsersPerRound;){
			userIds.insert(*iter);
			iter = m_pendingAudienceUsers.erase(iter);
		}
	}

	QList<PendingMemberEvent> failed;
	for (PendingMemberEvent& event : events){
		if (!NotifyMembers(event)){
			failed.append(std::move(event));
		}
	}

	// The contracts of an organization join the queue by their IDs: none of them is read here
	if (!tenantIds.isEmpty()){
		bool isRead = true;
		const QByteArrayList contractIds = m_contractProviderCompPtr->GetOfferingContractIds(
					tenantIds.contains(QByteArray()) ? QByteArrayList() : QByteArrayList(tenantIds.cbegin(), tenantIds.cend()),
					QByteArrayList(),
					&isRead);
		if (isRead){
			QMutexLocker locker(&m_pendingMutex);
			m_pendingAudienceContracts.unite(QSet<QByteArray>(contractIds.cbegin(), contractIds.cend()));
			tenantIds.clear();
		}
	}

	if (!userIds.isEmpty()){
		bool isRead = true;
		const QByteArrayList contractIds = m_contractProviderCompPtr->GetOfferingContractIds(
					QByteArrayList(),
					QByteArrayList(userIds.cbegin(), userIds.cend()),
					&isRead);
		if (isRead){
			QMutexLocker locker(&m_pendingMutex);
			m_pendingAudienceContracts.unite(QSet<QByteArray>(contractIds.cbegin(), contractIds.cend()));
			userIds.clear();
		}
	}

	// A portion of the queue at a time: tens of thousands of contracts must not hold the thread of the server
	QByteArrayList portion;
	{
		QMutexLocker locker(&m_pendingMutex);
		for (auto iter = m_pendingAudienceContracts.begin(); iter != m_pendingAudienceContracts.end() && portion.size() < s_reconciledContractsPerRound;){
			portion.append(*iter);
			iter = m_pendingAudienceContracts.erase(iter);
		}
	}

	const QDateTime now = QDateTime::currentDateTimeUtc();
	QSet<QByteArray> unreconciledIds;
	for (const QByteArray& contractId : std::as_const(portion)){
		imtauth::IContractInfoUniquePtr contractPtr = m_contractProviderCompPtr->GetContract(contractId);
		if (contractPtr.IsValid() && !ReconcileContractOffers(*contractPtr, now)){
			unreconciledIds.insert(contractId);
		}
	}

	if (!failed.isEmpty() || !tenantIds.isEmpty() || !userIds.isEmpty() || !unreconciledIds.isEmpty()){
		QMutexLocker locker(&m_pendingMutex);
		m_pendingMemberEvents.append(failed);
		m_pendingAudienceChanges.unite(tenantIds);
		m_pendingAudienceUsers.unite(userIds);
		m_pendingAudienceContracts.unite(unreconciledIds);
	}
}


bool CContractNotificationPublisherComp::ReconcileContractOffers(const imtauth::IContractInfo& contract, const QDateTime& now) const
{
	if (!imtauth::IsInternalContract(contract) || (!contract.IsPersonalAcceptanceRequired() && imtauth::FindAudienceParty(contract) < 0)){
		return true;
	}

	const auto state = imtauth::ComputeContractState(contract, now).state;
	if (state != imtauth::CS_SIGNED && state != imtauth::CS_ACTIVE){
		return true;
	}

	QMutexLocker deliveryLocker(&m_offerDeliveryMutex);

	// The users of the groups keep their offers in the inbox of the organization, the users of the list in their own
	imtnotify::INotificationSender::Audience retained;
	retained.productId = contract.GetProductId();
	retained.tenantId = contract.GetInitiatorTenantId();
	imtnotify::INotificationSender::Audience retainedListed;
	retainedListed.productId = contract.GetProductId();

	// The users of the groups answer only a contract that needs the acceptance
	if (contract.IsPersonalAcceptanceRequired()){
		imtauth::ContractMembers members;
		if (!m_contractProviderCompPtr->GetContractMembers(contract.GetContractId(), members)){
			// Incomplete membership must never look like a definite loss of eligibility.
			return false;
		}

		for (const imtauth::ContractMember& member : members){
			if (!member.userId.isEmpty()){
				retained.userIds.append(member.userId);
			}
		}
	}

	// The users of the list who did not answer keep their offers; a user taken out of the list loses it
	if (!AppendUnansweredAudience(contract, retainedListed.userIds)){
		return false;
	}

	const QByteArray groupKey = TermsOfferKey(contract.GetContractId());
	const bool isWithdrawn = m_notificationSenderCompPtr->WithdrawExcept(retained, groupKey);

	return m_notificationSenderCompPtr->WithdrawExcept(retainedListed, groupKey) && isWithdrawn;
}


bool CContractNotificationPublisherComp::AppendUnansweredAudience(const imtauth::IContractInfo& contract, QByteArrayList& userIds) const
{
	if (imtauth::FindAudienceParty(contract) < 0){
		return true;
	}

	constexpr int s_pageSize = imtauth::IContractAudience::s_maxListedUsers;
	QByteArray afterUserId;
	for (;;){
		QByteArrayList pageIds;
		if (!m_contractAudienceCompPtr->GetUnansweredUserIds(contract.GetContractId(), contract.IsPersonalAcceptanceRequired(), true, afterUserId, s_pageSize, pageIds)){
			return false;
		}

		userIds.append(pageIds);
		if (pageIds.size() < s_pageSize){
			return true;
		}

		afterUserId = pageIds.last();
	}
}


bool CContractNotificationPublisherComp::WithdrawEndedOffers()
{
	bool isRead = true;
	const QByteArrayList contractIds = m_contractProviderCompPtr->GetEndedGroupContractIds(&isRead);
	if (!isRead){
		return true;
	}

	// Only the contracts not withdrawn yet are read, a portion of them at a time: the thread of the server waits
	const QDateTime now = QDateTime::currentDateTimeUtc();
	int readCount = 0;
	for (const QByteArray& contractId : contractIds){
		if (m_retiredOfferContracts.contains(contractId) || m_visitedEndedContracts.contains(contractId)){
			continue;
		}

		if (readCount++ == s_reconciledContractsPerRound){
			return false;
		}

		// A contract whose offers could not be withdrawn waits for the next pass, not for the next portion
		m_visitedEndedContracts.insert(contractId);
		imtauth::IContractInfoUniquePtr contractPtr = m_contractProviderCompPtr->GetContract(contractId);
		if (!contractPtr.IsValid() || !imtauth::ShouldWithdrawGroupContractOffers(*contractPtr, now)){
			continue;
		}

		// From the inbox of the organization and from the personal inboxes of the users of the list
		if (TenantNotification::Withdraw(m_notificationSenderCompPtr.GetPtr(), contractPtr->GetInitiatorTenantId(), TermsOfferKey(contractId), contractPtr->GetProductId())
					&& TenantNotification::Withdraw(m_notificationSenderCompPtr.GetPtr(), QByteArray(), TermsOfferKey(contractId), contractPtr->GetProductId())){
			m_retiredOfferContracts.insert(contractId);
		}
	}

	m_visitedEndedContracts.clear();

	return true;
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


