// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


#include <QtCore/QMutex>
#include <QtCore/QSet>
#include <QtCore/QTimer>

// ACF includes
#include <imod/CMultiModelDispatcherBase.h>
#include <imod/IModel.h>

// ImtCore includes
#include <imtauth/IContractAudience.h>
#include <imtauth/IContractProvider.h>
#include <imtauth/ITenantManager.h>
#include <imtauth/ITenantMembershipManager.h>
#include <imtauthgql/ContractNotificationPlan.h>
#include <imtbase/IObjectCollection.h>
#include <imtnotify/INotificationSender.h>
#include <imtservergql/CGqlPublisherCompBase.h>


namespace imtauthgql
{


/**
	Tells the parties about their contracts.
	Every change goes to the sessions of the parties (OnContractNotification); internal changes go only to group
	members and to who may see the contracts, in the initiator's tenant, and to the users they address, in their
	personal space. The views can then read the contract again, and to the servers of the products (OnContractsChanged), so they drop the access they keep for their sessions.
	The events a party acts on go to the notification center of the user responsible for the contract there, or of
	its owner (ContractNotificationPlan decides what is told and withdrawn).
*/
class CContractNotificationPublisherComp:
			public imtservergql::CGqlPublisherCompBase,
			protected imod::CMultiModelDispatcherBase
{
public:
	typedef imtservergql::CGqlPublisherCompBase BaseClass;
	typedef imod::CMultiModelDispatcherBase BaseClass2;

	I_BEGIN_COMPONENT(CContractNotificationPublisherComp);
		I_ASSIGN(m_contractProviderCompPtr, "ContractManager", "Contracts whose events are told", true, "ContractManager");
		I_ASSIGN_TO(m_contractModelCompPtr, m_contractProviderCompPtr, true);
		I_ASSIGN(m_tenantManagerCompPtr, "TenantManager", "Organizations: their owners and names", true, "TenantManager");
		I_ASSIGN(m_membershipManagerCompPtr, "MembershipManager", "Members of the organizations: a responsible user who left is not told", true, "TenantMembershipManager");
		I_ASSIGN(m_notificationSenderCompPtr, "NotificationSender", "Notification center that keeps the notifications of the users", false, "NotificationSender");
		I_ASSIGN(m_userCollectionCompPtr, "UserCollection", "Users: the name of the user who made the change", false, "UserCollection");
		I_ASSIGN(m_contractAudienceCompPtr, "ContractAudience", "The users the contracts with people address: they receive the offers too", true, "ContractAudience");
	I_END_COMPONENT;

protected:
	// reimplemented (imtgql::IGqlSubscriberController)
	virtual bool IsRequestSupported(const imtgql::CGqlRequest& gqlRequest) const override;
	virtual bool IsOpenFor(SubscriberKind subscriberKind, const imtgql::CGqlRequest& gqlRequest) const override;

	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;
	virtual void OnComponentDestroyed() override;

	// reimplemented (imod::CMultiModelDispatcherBase)
	virtual void OnModelChanged(int modelId, const istd::IChangeable::ChangeSet& changeSet) override;

private:
	/**
		Tell the subscribers of the organizations that the contracts of the events changed: the subscriptions are passed twice,
		whatever the number of the contracts. Of an internal contract only the users of its
		groups and who may see the contracts are told: the subscribers are looked up among them, not the users of the groups among the subscribers.
	*/
	void PushChanges(const QList<QVariantMap>& events) const;
	void PushChangeToProductServers(const QByteArray& contractId, const QByteArray& productId) const;
	void Execute(const ContractNotificationPlan::Plan& plan, const imtauth::IContractInfo& contract) const;
	/**
		The users of the organization told about its contract: the owner and the responsible user while a member, not the actor.
	*/
	QByteArrayList SelectOrganizationRecipients(const QByteArray& contractId, const QByteArray& tenantId, const QByteArray& ownerId, const QByteArray& actorId) const;
	/**
		Ask the users of the groups of an internal contract to answer it, or withdraw the question from a user who answered.
		The organization learns the answers; the users of the list learn that they were taken out of it and that the contract ends.
	*/
	struct PendingMemberEvent
	{
		QVariantMap event;
		imtnotify::ObjectLinkInfo actor;
	};
	bool NotifyMembers(PendingMemberEvent& pending) const;
	bool NotifyAnswer(const PendingMemberEvent& pending, const imtauth::IContractInfo& contract) const;
	bool NotifyAudience(PendingMemberEvent& pending, const imtauth::IContractInfo& contract) const;
	void RetryAndReconcileOffers();
	bool ReconcileContractOffers(const imtauth::IContractInfo& contract, const QDateTime& now) const;

	/**
		Add the users of the list of the contract who did not answer, a page at a time.
		\return False when the list could not be read completely.
	*/
	bool AppendUnansweredAudience(const imtauth::IContractInfo& contract, QByteArrayList& userIds) const;
	/// False while ended contracts are left for the next round
	bool WithdrawEndedOffers();
	QString FindTenantName(const QByteArray& tenantId) const;
	QString GetPushCommandId() const;

private:
	I_REF(imtauth::IContractProvider, m_contractProviderCompPtr);
	I_REF(imod::IModel, m_contractModelCompPtr);
	I_REF(imtauth::ITenantManager, m_tenantManagerCompPtr);
	I_REF(imtauth::ITenantMembershipManager, m_membershipManagerCompPtr);
	I_REF(imtnotify::INotificationSender, m_notificationSenderCompPtr);
	I_REF(imtbase::IObjectCollection, m_userCollectionCompPtr);
	I_REF(imtauth::IContractAudience, m_contractAudienceCompPtr);

	QTimer m_offersCleanupTimer;
	QTimer m_offerRetryTimer;
	QMutex m_pendingMutex;
	mutable QMutex m_offerDeliveryMutex;
	QList<PendingMemberEvent> m_pendingMemberEvents;
	// An empty tenant id requests a sweep of all tenants, for group and user collection changes.
	QSet<QByteArray> m_pendingAudienceChanges;
	// Changed users: only the contracts that can concern them are checked, not those of a whole organization.
	QSet<QByteArray> m_pendingAudienceUsers;
	QSet<QByteArray> m_pendingAudienceContracts;
	QSet<QByteArray> m_retiredOfferContracts;
	QSet<QByteArray> m_visitedEndedContracts;
};


} // namespace imtauthgql


