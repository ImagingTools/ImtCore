// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


#include <QtCore/QMutex>
#include <QtCore/QSet>
#include <QtCore/QTimer>

// ACF includes
#include <ilog/TLoggerCompWrap.h>
#include <imod/CMultiModelDispatcherBase.h>
#include <imod/IModel.h>

// ImtCore includes
#include <imtauth/IContractManager.h>


namespace imtauth
{


/**
	Offers the terms of the internal contracts in force to the users who became bound by them later: a user put into
	a group of a contract, a member who joined the organization with its groups, a group put into a group of a contract.
	The users, the groups and the memberships are changed through documents and collections alike: they are followed.
*/
class CContractMemberSyncComp:
			public ilog::CLoggerComponentBase,
			protected imod::CMultiModelDispatcherBase
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;
	typedef imod::CMultiModelDispatcherBase BaseClass2;

	I_BEGIN_COMPONENT(CContractMemberSyncComp);
		I_ASSIGN(m_userCollectionModelCompPtr, "UserCollection", "Users, followed for the changes of their groups", false, "UserCollection");
		I_ASSIGN(m_groupCollectionModelCompPtr, "GroupCollection", "Groups, followed for the changes of the groups including them", false, "GroupCollection");
		I_ASSIGN(m_membershipManagerModelCompPtr, "MembershipManager", "Memberships, followed for the members joining an organization", false, "MembershipManager");
		I_ASSIGN(m_contractManagerCompPtr, "ContractManager", "Contracts: their terms are offered", true, "ContractManager");
	I_END_COMPONENT;

protected:
	// reimplemented (icomp::CComponentBase)
	virtual void OnComponentCreated() override;
	virtual void OnComponentDestroyed() override;

	// reimplemented (imod::CMultiModelDispatcherBase)
	virtual void OnModelChanged(int modelId, const istd::IChangeable::ChangeSet& changeSet) override;

private:
	enum ModelId
	{
		MI_USERS,
		MI_GROUPS,
		MI_MEMBERSHIPS
	};

	/**
		The changed or inserted element of a collection; empty for another change.
	*/
	static QByteArray GetChangedElementId(const istd::IChangeable::ChangeSet& changeSet);
	void OfferWithRetry(ModelId modelId, const QByteArray& id);
	void RetryPendingOffers();

private:
	I_REF(imod::IModel, m_userCollectionModelCompPtr);
	I_REF(imod::IModel, m_groupCollectionModelCompPtr);
	I_REF(imod::IModel, m_membershipManagerModelCompPtr);
	I_REF(IContractManager, m_contractManagerCompPtr);

	QTimer m_retryTimer;
	QMutex m_retryMutex;
	QSet<QByteArray> m_pendingUsers;
	QSet<QByteArray> m_pendingGroups;
};


} // namespace imtauth
