// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// STL includes
#include <atomic>
#include <functional>

// Qt includes
#include <QtCore/QHash>
#include <QtCore/QMutex>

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
	virtual QByteArray ShareDocument(const IDocumentShareInfo& shareInfo, QString* errorMessagePtr = nullptr) override;
	virtual QByteArrayList ShareDocuments(const DocumentShares& shares, QString* errorMessagePtr = nullptr) override;
	virtual bool CanShare(const QByteArray& ownerTenantId, const QByteArray& targetTenantId, const QByteArray& contractId, QString* errorMessagePtr = nullptr) const override;
	virtual RelatedTenantInfos GetShareTargets(const QByteArray& ownerTenantId, bool* isReadPtr = nullptr) const override;
	virtual bool RemoveShares(const QByteArrayList& shareIds) override;
	virtual bool SetShareStatus(const QByteArrayList& shareIds, IDocumentShareInfo::ShareStatus status) override;
	virtual bool SetShareTargetGroups(const QByteArray& shareId, const QByteArrayList& groupIds) override;
	virtual bool SetShareDistribution(const QByteArrayList& shareIds, IDocumentShareInfo::DistributionMode mode, const QByteArrayList& groupIds) override;
	virtual bool UpdateShares(const QByteArrayList& shareIds, IDocumentShareInfo::AccessLevel accessLevel, const QDateTime& validUntil, const QString& message) override;
	virtual IDocumentShareInfoUniquePtr GetShare(const QByteArray& shareId) const override;
	virtual DocumentShares GetDocumentShares(const QByteArray& entityId, bool* isReadPtr = nullptr) const override;
	virtual DocumentShares GetIncomingShares(const QByteArray& targetTenantId) const override;
	virtual DocumentShares GetOutgoingShares(const QByteArray& ownerTenantId) const override;
	virtual QByteArrayList GetShareOwnerTenantIds(const QByteArray& targetTenantId) const override;
	virtual QByteArrayList GetEffectiveShareKeys(const QByteArray& targetTenantId) const override;
	virtual QByteArrayList GetDefaultDistributedShareKeys(const ITenantFilterParam& tenantFilter) const override;
	virtual IDocumentShareInfo::AccessLevel GetEffectiveAccessLevel(const QByteArray& entityId, const ITenantFilterParam& tenantFilter) const override;
	virtual DocumentSharingInfo GetDocumentSharingInfo(const QByteArray& entityId, const ITenantFilterParam& tenantFilter) const override;
	virtual bool IsShareEffective(const IDocumentShareInfo& share, const QByteArray& tenantId) const override;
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
				const QByteArray& targetTenantId,
				QByteArray& contractId,
				QString& ownerTenantName,
				QString& targetTenantName,
				QString& errorMessage) const;
	/**
		The organizations and contracts whose shares are effective for the tenant, reused for RelationshipCacheTimeout.
		Reading them anew binds the shares of the tenant made before the shares were bound to the contracts.
		\return The number of the bound and removed shares.
	*/
	int ReadRelatedTenants(const QByteArray& tenantId, RelatedTenantsCacheItem& effective) const;
	/**
		Bind the shares of the tenant without a contract to a contract of the two, remove the ones of two organizations without one.
		\return False when a share could not be read, bound or removed.
	*/
	bool BindUnboundShares(const QByteArray& tenantId, const RelatedTenantInfos& relatedTenants, int& changedCount) const;
	/// \param isReadPtr [optional] False when a share could not be read, so the list may miss shares.
	DocumentShares FindShares(const QByteArray& fieldId, const QByteArray& value, bool* isReadPtr = nullptr) const;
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
	mutable QHash<QByteArray, RelatedTenantsCacheItem> m_relatedTenantsCache;
};


} // namespace imtauth


