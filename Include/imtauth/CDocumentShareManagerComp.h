// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <atomic>
#include <functional>

// Qt includes
#include <QtCore/QCache>
#include <QtCore/QHash>
#include <QtCore/QMutex>
#include <QtCore/QSet>

// ACF includes
#include <ilog/TLoggerCompWrap.h>

// ImtCore includes
#include <imtauth/IDocumentShareManager.h>
#include <imtauth/ITenantRelationshipProvider.h>
#include <imtbase/IObjectCollection.h>
#include <imtbase/ITransactionManager.h>


namespace imtauth
{


/**
	Document share manager on top of an object collection of IDocumentShareInfo.
	A share is made under a contract of the owner and the target tenant, and gives access while the link of the two
	in this contract is in force and allows to share documents.
	A share is accepted on creation when AutoAccept is set, otherwise it waits for the target tenant.
	Any change of the manager, e.g. the one a subscription to the changes of the contracts makes, drops the related
	organizations it keeps.
	The documents users give from their personal spaces under a contract with people of an organization are suspended
	or resumed when the organization's contracts are read and the people of such a contract changed since the last time
	(the revision of its people, ContractAudienceRevisions): only then their owners are checked, in portions.
*/
class CDocumentShareManagerComp:
			public ilog::CLoggerComponentBase,
			virtual public IDocumentShareManager
{
public:
	typedef ilog::CLoggerComponentBase BaseClass;

	I_BEGIN_COMPONENT(CDocumentShareManagerComp);
		I_REGISTER_INTERFACE(IDocumentShareManager);
		I_ASSIGN(m_shareCollectionCompPtr, "ShareCollection", "Collection of the document shares", true, "ShareCollection");
		I_ASSIGN(m_shareFactoryCompPtr, "ShareFactory", "Factory of the document shares", true, "DocumentShareInfo");
		I_ASSIGN(m_relationshipProviderCompPtr, "RelationshipProvider", "Provider of the tenant relationships a share requires", true, "RelationshipProvider");
		I_ASSIGN(m_autoAcceptAttrPtr, "AutoAccept", "Activate new shares without the confirmation of the target tenant", true, true);
		I_ASSIGN(m_relationshipCacheTimeoutAttrPtr, "RelationshipCacheTimeout", "Seconds the related organizations of a tenant are reused before they are requested again", true, 10);
		I_ASSIGN(m_productIdAttrPtr, "ProductId", "Product whose contracts let the organizations share documents", true, "");
		I_ASSIGN(m_transactionManagerCompPtr, "TransactionManager", "Transactions of the database of the shares: a batch of shares is stored at once; without it a failed batch is taken back share by share", false, "TransactionManager");
		I_ASSIGN(m_defaultDistributionModeAttrPtr, "DefaultDistributionMode", "Who of the target organization sees a share under a contract it decided nothing for: 0 - only the members distributing the received documents, 1 - every member", true, 1);
	I_END_COMPONENT;

	// reimplemented (imtauth::IDocumentShareManager)
	virtual QByteArray ShareDocument(
				const IDocumentShareInfo& shareInfo,
				QString* errorMessagePtr = nullptr,
				imtbase::TenantType ownerTenantType = imtbase::TT_ORGANIZATION) override;
	virtual QByteArrayList ShareDocuments(
				const DocumentShares& shares,
				QString* errorMessagePtr = nullptr,
				imtbase::TenantType ownerTenantType = imtbase::TT_ORGANIZATION) override;
	virtual bool CanShare(
				const QByteArray& ownerTenantId,
				const QByteArray& targetTenantId,
				const QByteArray& contractId,
				QString* errorMessagePtr = nullptr,
				imtbase::TenantType ownerTenantType = imtbase::TT_ORGANIZATION) const override;
	virtual RelatedTenantInfos GetShareTargets(
				const QByteArray& ownerTenantId,
				bool* isReadPtr = nullptr,
				imtbase::TenantType ownerTenantType = imtbase::TT_ORGANIZATION) const override;
	virtual QList<ContractTitle> GetAudienceContractTitles(const QByteArray& tenantId, bool* isReadPtr = nullptr) const override;
	virtual bool RemoveShares(const QByteArrayList& shareIds) override;
	virtual bool SetShareStatus(const QByteArrayList& shareIds, IDocumentShareInfo::ShareStatus status) override;
	virtual bool SetShareTargetGroups(const QByteArray& shareId, const QByteArrayList& groupIds) override;
	virtual bool SetShareDistribution(const QByteArrayList& shareIds, IDocumentShareInfo::DistributionMode mode, const QByteArrayList& groupIds) override;
	virtual bool UpdateShares(const QByteArrayList& shareIds, IDocumentShareInfo::AccessLevel accessLevel, const QDateTime& validUntil, const QString& message) override;
	virtual IDocumentShareInfoUniquePtr GetShare(const QByteArray& shareId) const override;
	virtual DocumentShares GetDocumentShares(const QByteArray& entityId, bool* isReadPtr = nullptr) const override;
	virtual bool ListShares(const DocumentShareListRequest& request, DocumentShareListPage& page) const override;
	virtual QByteArrayList GetShareOwnerTenantIds(const QByteArray& targetTenantId) const override;
	virtual QByteArrayList GetEffectiveShareKeys(const QByteArray& targetTenantId) const override;
	virtual QByteArrayList GetDefaultDistributedShareKeys(const ITenantFilterParam& tenantFilter) const override;
	virtual IDocumentShareInfo::AccessLevel GetEffectiveAccessLevel(const QByteArray& entityId, const ITenantFilterParam& tenantFilter) const override;
	virtual DocumentSharingInfo GetDocumentSharingInfo(const QByteArray& entityId, const ITenantFilterParam& tenantFilter) const override;
	virtual bool IsShareEffective(
				const IDocumentShareInfo& share,
				const QByteArray& tenantId,
				imtbase::TenantType tenantType = imtbase::TT_ORGANIZATION) const override;
	virtual int RemoveUnrelatedShares(const QByteArray& tenantId) override;
	virtual int GetSharesRevision() const override;

protected:
	// reimplemented (istd::IChangeable)
	virtual void OnEndChanges(const ChangeSet& changeSet) override;

private:
	struct RelatedTenantsCacheItem
	{
		qint64 expiresAt = 0;
		QByteArrayList ownerTenantIds;
		QByteArrayList shareKeys;
		// The decisions of the tenant for the contracts of the keys it decided for
		QHash<QByteArray, ContractShareDistribution> distributions;
		// The contracts with people were read as well: without them a document of a user cannot be told from another one
		bool isComplete = false;
	};

	/// The people of a contract with people the documents of its users were last suspended or resumed for
	struct AudienceState
	{
		qint64 revision = -1;
		bool isAcceptanceRequired = false;
	};

	/**
		Tell whether the distribution lets the user of the filter see the document.
	*/
	static bool IsDistributedTo(int distributionMode, const QByteArrayList& groupIds, const ITenantFilterParam& tenantFilter);
	/**
		The distribution of the contract of the key: the decision of the tenant, otherwise the one of the product.
	*/
	ContractShareDistribution GetKeyDistribution(const RelatedTenantsCacheItem& effective, const QByteArray& shareKey) const;

	/**
		Check the owner and the target of a share and its contract; an empty contract becomes the first one of the two allowing to share.
	*/
	bool CheckShareParties(
				const QByteArray& ownerTenantId,
				imtbase::TenantType ownerTenantType,
				const QByteArray& targetTenantId,
				QByteArray& contractId,
				QString& ownerTenantName,
				QString& targetTenantName,
				QString& errorMessage) const;
	/**
		The organizations and contracts whose shares are effective for the tenant, reused for RelationshipCacheTimeout
		unless isCacheUsed is false. Reading them anew binds the shares of the tenant made before the shares were bound
		to the contracts, and suspends or resumes the documents of the users whose contracts changed.
		\return The number of the bound and removed shares.
	*/
	int ReadRelatedTenants(const QByteArray& tenantId, RelatedTenantsCacheItem& effective, bool isCacheUsed = true) const;
	/**
		The keys of the organizations and the contracts with people the user may give its documents under now.
	*/
	QByteArrayList GetPersonalShareKeys(const QByteArray& userId) const;
	/**
		Bind the shares of the tenant without a contract to a contract of the two, remove the ones of two organizations without one.
		\return False when a share could not be read, bound or removed.
	*/
	bool BindUnboundShares(const QByteArray& tenantId, const RelatedTenantInfos& relatedTenants, int& changedCount) const;
	/**
		Suspend or resume the documents of the users of the contracts with people of the tenant whose people changed
		since the last time. A contract that could not be gone through is gone through by the next reading.
	*/
	void ReconcileAudienceShares(const QByteArray& tenantId, const AudienceSharingContracts& contracts) const;
	/**
		Suspend the active documents of the users the contract does not bind, resume the suspended ones of the bound users,
		reading the shares and checking their owners in portions.
		\return False when a share or the people could not be read, or a share not changed.
	*/
	bool ReconcileContractShares(const QByteArray& tenantId, const QByteArray& contractId) const;
	/// The shares the tenant received under the contract, \a count of them from \a offset in the order of their IDs
	bool ReadContractShares(const QByteArray& tenantId, const QByteArray& contractId, int offset, int count, DocumentShares& shares) const;
	/**
		The documents of users among the shares whose owner the contract they were given under does not bind now.
		\return False when a share or the people of a contract could not be read.
	*/
	bool FindUnboundUserShares(const QByteArrayList& shareIds, QSet<QByteArray>& unboundShareIds) const;
	/// \param isReadPtr [optional] False when a share could not be read, so the list may miss shares.
	DocumentShares FindShares(const QByteArray& fieldId, const QByteArray& value, bool* isReadPtr = nullptr) const;
	/// The shares the filter selects, \a count of them from \a offset (negative: to the end). \return False when a share could not be read.
	bool ReadShares(int offset, int count, const iprm::IParamsSet& filterParams, DocumentShares& shares) const;
	bool StoreShare(const IDocumentShareInfo& shareInfo, bool isNew);
	static ChangeSet CreateSharesChangeSet(const QByteArrayList& entityIds);

	/// Changes a share; false when it stays as it is
	typedef std::function<bool(IDocumentShareInfo& share)> ShareChange;
	/**
		Change the stored shares together: every share is read first, then the changed ones are stored all or none,
		in a transaction, or without one by putting back the shares as they were.
		\return False when a share could not be read or stored; nothing is changed then.
	*/
	bool ChangeShares(const QByteArrayList& shareIds, const ShareChange& change);

private:
	I_REF(imtbase::IObjectCollection, m_shareCollectionCompPtr);
	I_FACT(IDocumentShareInfo, m_shareFactoryCompPtr);
	I_REF(ITenantRelationshipProvider, m_relationshipProviderCompPtr);
	I_ATTR(bool, m_autoAcceptAttrPtr);
	I_ATTR(int, m_relationshipCacheTimeoutAttrPtr);
	I_ATTR(QByteArray, m_productIdAttrPtr);
	I_ATTR(int, m_defaultDistributionModeAttrPtr);
	I_REF(imtbase::ITransactionManager, m_transactionManagerCompPtr);

	std::atomic<int> m_sharesRevision{0};

	mutable QMutex m_relatedTenantsCacheMutex;
	// One batch at a time: a transaction of the database is one of the thread, and the collections leave theirs to it meanwhile
	QMutex m_batchMutex;
	// The organizations read since the last change; bounded, the least recently used goes first
	static constexpr int s_maxRelatedTenantsCacheEntries = 10000;
	mutable QCache<QByteArray, RelatedTenantsCacheItem> m_relatedTenantsCache{s_maxRelatedTenantsCacheEntries};

	// The owners of the documents of a contract with people are checked this many at once
	static constexpr int s_audiencePortionSize = 500;
	mutable QMutex m_audienceStatesMutex;
	// By the tenant, its contracts with people in force when they were read last
	mutable QHash<QByteArray, QHash<QByteArray, AudienceState>> m_audienceStates;
};


} // namespace imtauth


