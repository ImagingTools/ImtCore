// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/CDocumentShareManagerComp.h>


// Qt includes
#include <QtCore/QDateTime>
#include <QtCore/QHash>
#include <QtCore/QUuid>

// ACF includes
#include <istd/CChangeNotifier.h>
#include <istd/TDelPtr.h>
#include <iprm/CParamsSet.h>

// ImtCore includes
#include <imtbase/CComplexCollectionFilter.h>
#include <imtbase/IObjectCollectionIterator.h>
#include <imtbase/imtbase.h>


namespace imtauth
{


// reimplemented (imtauth::IDocumentShareManager)

QByteArray CDocumentShareManagerComp::ShareDocument(const IDocumentShareInfo& shareInfo, QString* errorMessagePtr)
{
	QString errorMessage;
	QString ownerTenantName;
	QString targetTenantName;
	QByteArray contractId = shareInfo.GetContractId();

	const QByteArray ownerTenantId = shareInfo.GetOwnerTenantId();
	const QByteArray targetTenantId = shareInfo.GetTargetTenantId();
	const IDocumentShareInfo::AccessLevel accessLevel = shareInfo.GetAccessLevel();

	if (shareInfo.GetEntityId().isEmpty()){
		errorMessage = QStringLiteral("Document, owner organization and target organization are required");
	}
	else if (accessLevel != IDocumentShareInfo::DAL_VIEW && accessLevel != IDocumentShareInfo::DAL_EDIT){
		errorMessage = QStringLiteral("Invalid access level");
	}
	else{
		CheckShareParties(ownerTenantId, targetTenantId, contractId, ownerTenantName, targetTenantName, errorMessage);
	}

	if (!errorMessage.isEmpty()){
		if (errorMessagePtr != nullptr){
			*errorMessagePtr = errorMessage;
		}

		return QByteArray();
	}

	const QDateTime now = QDateTime::currentDateTimeUtc();

	// A share that cannot be read may be the existing one: a second share beside it is not created
	bool isShareRead = false;
	IDocumentShareInfoSharedPtr storedPtr;
	IDocumentShareInfoSharedPtr unboundPtr;
	for (const IDocumentShareInfoSharedPtr& existingPtr : FindShares("EntityId", shareInfo.GetEntityId(), &isShareRead)){
		if (existingPtr->GetTargetTenantId() != targetTenantId){
			continue;
		}

		if (existingPtr->GetContractId() == contractId){
			storedPtr = existingPtr;
			break;
		}

		if (existingPtr->GetContractId().isEmpty()){
			unboundPtr = existingPtr;
		}
	}

	if (!isShareRead){
		if (errorMessagePtr != nullptr){
			*errorMessagePtr = QStringLiteral("The shares of the document could not be read. Try again.");
		}

		return QByteArray();
	}

	// A share made before the shares were bound to the contracts becomes the share under this contract
	if (!storedPtr.IsValid()){
		storedPtr = unboundPtr;
	}

	const bool isNew = !storedPtr.IsValid();
	if (isNew){
		IDocumentShareInfoUniquePtr newSharePtr = m_shareFactoryCompPtr.CreateInstance();
		if (!newSharePtr.IsValid() || !newSharePtr->CopyFrom(shareInfo)){
			if (errorMessagePtr != nullptr){
				*errorMessagePtr = QStringLiteral("The document share could not be created");
			}

			SendErrorMessage(0, QStringLiteral("Document share for '%1' could not be created from the given data").arg(QString::fromUtf8(shareInfo.GetEntityId())), "CDocumentShareManagerComp");

			return QByteArray();
		}

		newSharePtr->SetShareId(QUuid::createUuid().toByteArray(QUuid::WithoutBraces));
		newSharePtr->SetContractId(contractId);
		newSharePtr->SetTargetGroupIds(QByteArrayList());
		newSharePtr->SetDistributionMode(IDocumentShareInfo::DDM_CONTRACT_DEFAULT);
		newSharePtr->SetStatus(*m_autoAcceptAttrPtr ? IDocumentShareInfo::DSS_ACTIVE : IDocumentShareInfo::DSS_PENDING);
		newSharePtr->SetCreatedAt(now);

		storedPtr = IDocumentShareInfoSharedPtr::CreateFromUnique(std::move(newSharePtr));
	}
	else{
		if (storedPtr->GetOwnerTenantId() != ownerTenantId){
			if (errorMessagePtr != nullptr){
				*errorMessagePtr = QStringLiteral("The document belongs to another organization");
			}

			return QByteArray();
		}

		// The owner changes the terms of the share; the distribution and a refusal are the decisions of the target tenant
		storedPtr->SetCollectionId(shareInfo.GetCollectionId());
		storedPtr->SetEntityName(shareInfo.GetEntityName());
		storedPtr->SetContractId(contractId);
		storedPtr->SetAccessLevel(accessLevel);
		storedPtr->SetValidUntil(shareInfo.GetValidUntil());
		storedPtr->SetMessage(shareInfo.GetMessage());
	}

	storedPtr->SetOwnerTenantName(ownerTenantName);
	storedPtr->SetTargetTenantName(targetTenantName);
	storedPtr->SetUpdatedAt(now);

	if (!StoreShare(*storedPtr, isNew)){
		if (errorMessagePtr != nullptr){
			*errorMessagePtr = QStringLiteral("The document share could not be stored");
		}

		return QByteArray();
	}

	return storedPtr->GetShareId();
}


QByteArrayList CDocumentShareManagerComp::ShareDocuments(const DocumentShares& shares, QString* errorMessagePtr)
{
	QMutexLocker batchLocker(&m_batchMutex);

	QByteArrayList entityIds;
	for (const IDocumentShareInfoSharedPtr& sharePtr : shares){
		if (!sharePtr.IsValid()){
			if (errorMessagePtr != nullptr){
				*errorMessagePtr = QStringLiteral("The document share is not valid");
			}

			return QByteArrayList();
		}

		if (!entityIds.contains(sharePtr->GetEntityId())){
			entityIds.append(sharePtr->GetEntityId());
		}
	}

	const bool isTransactionUsed = m_transactionManagerCompPtr.IsValid() && m_transactionManagerCompPtr->StartTransaction();
	if (m_transactionManagerCompPtr.IsValid() && !isTransactionUsed){
		SendWarningMessage(0, QStringLiteral("The transaction of the document shares could not be started, a failed batch is taken back share by share"), "CDocumentShareManagerComp");
	}

	// Without a transaction the shares before the batch are kept, to put them back
	QHash<QByteArray, IDocumentShareInfoSharedPtr> previousShares;
	if (!isTransactionUsed){
		for (const QByteArray& entityId : std::as_const(entityIds)){
			bool isRead = false;
			for (const IDocumentShareInfoSharedPtr& existingPtr : FindShares("EntityId", entityId, &isRead)){
				previousShares.insert(existingPtr->GetShareId(), existingPtr);
			}

			if (!isRead){
				if (errorMessagePtr != nullptr){
					*errorMessagePtr = QStringLiteral("The shares of the document could not be read. Try again.");
				}

				return QByteArrayList();
			}
		}
	}

	QByteArrayList retVal;
	bool isDone = true;
	for (const IDocumentShareInfoSharedPtr& sharePtr : shares){
		const QByteArray shareId = ShareDocument(*sharePtr, errorMessagePtr);
		if (shareId.isEmpty()){
			isDone = false;

			break;
		}

		if (!retVal.contains(shareId)){
			retVal.append(shareId);
		}
	}

	if (isTransactionUsed){
		if (isDone && m_transactionManagerCompPtr->EndTransaction()){
			return retVal;
		}

		if (isDone){
			if (errorMessagePtr != nullptr){
				*errorMessagePtr = QStringLiteral("The document shares could not be stored");
			}
		}

		m_transactionManagerCompPtr->CancelTransaction();
	}
	else if (isDone){
		return retVal;
	}
	else{
		for (const QByteArray& shareId : std::as_const(retVal)){
			const IDocumentShareInfoSharedPtr previousPtr = previousShares.value(shareId);
			const bool isTakenBack = previousPtr.IsValid() ? StoreShare(*previousPtr, false) : RemoveShares({shareId});
			if (!isTakenBack){
				SendErrorMessage(0, QStringLiteral("The document share '%1' of a failed batch could not be taken back").arg(QString::fromUtf8(shareId)), "CDocumentShareManagerComp");
			}
		}
	}

	// The lists showing the documents read the shares again
	const ChangeSet changeSet = CreateSharesChangeSet(entityIds);
	istd::CChangeNotifier changeNotifier(this, &changeSet);

	return QByteArrayList();
}


bool CDocumentShareManagerComp::CanShare(const QByteArray& ownerTenantId, const QByteArray& targetTenantId, const QByteArray& contractId, QString* errorMessagePtr) const
{
	QByteArray checkedContractId = contractId;
	QString ownerTenantName;
	QString targetTenantName;
	QString errorMessage;
	if (CheckShareParties(ownerTenantId, targetTenantId, checkedContractId, ownerTenantName, targetTenantName, errorMessage)){
		return true;
	}

	if (errorMessagePtr != nullptr){
		*errorMessagePtr = errorMessage;
	}

	return false;
}


RelatedTenantInfos CDocumentShareManagerComp::GetShareTargets(const QByteArray& ownerTenantId, bool* isReadPtr) const
{
	RelatedTenantInfos retVal;
	if (isReadPtr != nullptr){
		*isReadPtr = false;
	}

	if (ownerTenantId.isEmpty()){
		return retVal;
	}

	bool isRead = false;
	const RelatedTenantInfos relatedTenants = m_relationshipProviderCompPtr->GetRelatedTenants(ownerTenantId, *m_productIdAttrPtr, nullptr, &isRead);
	if (isReadPtr != nullptr){
		*isReadPtr = isRead;
	}

	if (!isRead){
		return retVal;
	}

	for (const RelatedTenantInfo& relatedTenant : relatedTenants){
		if (relatedTenant.isEffective && !relatedTenant.sharingContracts.isEmpty() && relatedTenant.tenantId != ownerTenantId){
			retVal.append(relatedTenant);
		}
	}

	return retVal;
}


bool CDocumentShareManagerComp::RemoveShares(const QByteArrayList& shareIds)
{
	if (shareIds.isEmpty()){
		return true;
	}

	// The documents whose shares go, for the lists showing them
	QByteArrayList entityIds;
	for (const QByteArray& shareId : shareIds){
		const IDocumentShareInfoUniquePtr sharePtr = GetShare(shareId);
		if (sharePtr.IsValid() && !entityIds.contains(sharePtr->GetEntityId())){
			entityIds.append(sharePtr->GetEntityId());
		}
	}

	const ChangeSet changeSet = CreateSharesChangeSet(entityIds);
	istd::CChangeNotifier changeNotifier(this, &changeSet);

	const bool retVal = m_shareCollectionCompPtr->RemoveElements(shareIds);
	++m_sharesRevision;

	return retVal;
}


bool CDocumentShareManagerComp::SetShareStatus(const QByteArrayList& shareIds, IDocumentShareInfo::ShareStatus status)
{
	return ChangeShares(shareIds, [status](IDocumentShareInfo& share){
		if (share.GetStatus() == status){
			return false;
		}

		share.SetStatus(status);

		return true;
	});
}


bool CDocumentShareManagerComp::SetShareTargetGroups(const QByteArray& shareId, const QByteArrayList& groupIds)
{
	return SetShareDistribution({shareId}, groupIds.isEmpty() ? IDocumentShareInfo::DDM_ALL_MEMBERS : IDocumentShareInfo::DDM_GROUPS, groupIds);
}


bool CDocumentShareManagerComp::SetShareDistribution(const QByteArrayList& shareIds, IDocumentShareInfo::DistributionMode mode, const QByteArrayList& groupIds)
{
	if (		mode != IDocumentShareInfo::DDM_UNDISTRIBUTED &&
				mode != IDocumentShareInfo::DDM_ALL_MEMBERS &&
				mode != IDocumentShareInfo::DDM_GROUPS &&
				mode != IDocumentShareInfo::DDM_CONTRACT_DEFAULT){
		return false;
	}

	QByteArrayList targetGroupIds;
	if (mode == IDocumentShareInfo::DDM_GROUPS){
		for (const QByteArray& groupId : groupIds){
			if (!groupId.isEmpty() && !targetGroupIds.contains(groupId)){
				targetGroupIds << groupId;
			}
		}

		// Giving a document to no group is giving it to nobody but the distributors
		if (targetGroupIds.isEmpty()){
			mode = IDocumentShareInfo::DDM_UNDISTRIBUTED;
		}
	}

	return ChangeShares(shareIds, [mode, &targetGroupIds](IDocumentShareInfo& share){
		if (share.GetDistributionMode() == mode && share.GetTargetGroupIds() == targetGroupIds){
			return false;
		}

		share.SetDistributionMode(mode);
		share.SetTargetGroupIds(targetGroupIds);

		return true;
	});
}


bool CDocumentShareManagerComp::UpdateShares(
			const QByteArrayList& shareIds,
			IDocumentShareInfo::AccessLevel accessLevel,
			const QDateTime& validUntil,
			const QString& message)
{
	if (accessLevel != IDocumentShareInfo::DAL_VIEW && accessLevel != IDocumentShareInfo::DAL_EDIT){
		return false;
	}

	return ChangeShares(shareIds, [accessLevel, &validUntil, &message](IDocumentShareInfo& share){
		if (share.GetAccessLevel() == accessLevel && share.GetValidUntil() == validUntil && share.GetMessage() == message){
			return false;
		}

		share.SetAccessLevel(accessLevel);
		share.SetValidUntil(validUntil);
		share.SetMessage(message);

		return true;
	});
}


IDocumentShareInfoUniquePtr CDocumentShareManagerComp::GetShare(const QByteArray& shareId) const
{
	if (shareId.isEmpty()){
		return nullptr;
	}

	imtbase::IObjectCollection::DataPtr dataPtr;
	if (!m_shareCollectionCompPtr->GetObjectData(shareId, dataPtr)){
		return nullptr;
	}

	const IDocumentShareInfo* storedSharePtr = dynamic_cast<const IDocumentShareInfo*>(dataPtr.GetPtr());
	if (storedSharePtr == nullptr){
		return nullptr;
	}

	IDocumentShareInfoUniquePtr sharePtr = m_shareFactoryCompPtr.CreateInstance();
	if (!sharePtr.IsValid() || !sharePtr->CopyFrom(*storedSharePtr)){
		return nullptr;
	}

	return sharePtr;
}


DocumentShares CDocumentShareManagerComp::GetDocumentShares(const QByteArray& entityId, bool* isReadPtr) const
{
	return FindShares("EntityId", entityId, isReadPtr);
}


DocumentShares CDocumentShareManagerComp::GetIncomingShares(const QByteArray& targetTenantId) const
{
	return FindShares("TargetTenantId", targetTenantId);
}


DocumentShares CDocumentShareManagerComp::GetOutgoingShares(const QByteArray& ownerTenantId) const
{
	return FindShares("OwnerTenantId", ownerTenantId);
}


QByteArrayList CDocumentShareManagerComp::GetShareOwnerTenantIds(const QByteArray& targetTenantId) const
{
	RelatedTenantsCacheItem effective;
	ReadRelatedTenants(targetTenantId, effective);

	return effective.ownerTenantIds;
}


QByteArrayList CDocumentShareManagerComp::GetEffectiveShareKeys(const QByteArray& targetTenantId) const
{
	RelatedTenantsCacheItem effective;
	ReadRelatedTenants(targetTenantId, effective);

	return effective.shareKeys;
}


QByteArrayList CDocumentShareManagerComp::GetDefaultDistributedShareKeys(const ITenantFilterParam& tenantFilter) const
{
	RelatedTenantsCacheItem effective;
	ReadRelatedTenants(tenantFilter.GetTenantId(), effective);

	QByteArrayList retVal;
	for (const QByteArray& shareKey : effective.shareKeys){
		const ContractShareDistribution distribution = GetKeyDistribution(effective, shareKey);
		if (IsDistributedTo(distribution.distributionMode, distribution.groupIds, tenantFilter)){
			retVal.append(shareKey);
		}
	}

	return retVal;
}


IDocumentShareInfo::AccessLevel CDocumentShareManagerComp::GetEffectiveAccessLevel(const QByteArray& entityId, const ITenantFilterParam& tenantFilter) const
{
	return GetDocumentSharingInfo(entityId, tenantFilter).accessLevel;
}


DocumentSharingInfo CDocumentShareManagerComp::GetDocumentSharingInfo(const QByteArray& entityId, const ITenantFilterParam& tenantFilter) const
{
	DocumentSharingInfo retVal;

	const QByteArray tenantId = tenantFilter.GetTenantId();
	if (entityId.isEmpty() || tenantId.isEmpty()){
		return retVal;
	}

	RelatedTenantsCacheItem effective;
	ReadRelatedTenants(tenantId, effective);
	const QDateTime now = QDateTime::currentDateTimeUtc();

	for (const IDocumentShareInfoSharedPtr& sharePtr : FindShares("EntityId", entityId)){
		const QByteArray contractId = sharePtr->GetContractId();
		if (contractId.isEmpty()){
			continue;
		}

		// The own document: the contracts it is shared under
		if (sharePtr->GetOwnerTenantId() == tenantId){
			if (!retVal.contractIds.contains(contractId)){
				retVal.contractIds.append(contractId);
			}

			continue;
		}

		const QByteArray shareKey = MakeShareKey(sharePtr->GetOwnerTenantId(), contractId);
		if (		sharePtr->GetTargetTenantId() != tenantId ||
					sharePtr->GetStatus() != IDocumentShareInfo::DSS_ACTIVE ||
					!effective.shareKeys.contains(shareKey) ||
					(sharePtr->GetValidUntil().isValid() && sharePtr->GetValidUntil() <= now)){
			continue;
		}

		bool isDistributed = false;
		if (sharePtr->GetDistributionMode() == IDocumentShareInfo::DDM_CONTRACT_DEFAULT){
			const ContractShareDistribution distribution = GetKeyDistribution(effective, shareKey);
			isDistributed = IsDistributedTo(distribution.distributionMode, distribution.groupIds, tenantFilter);
		}
		else{
			isDistributed = IsDistributedTo(sharePtr->GetDistributionMode(), sharePtr->GetTargetGroupIds(), tenantFilter);
		}

		if (!isDistributed){
			continue;
		}

		if (sharePtr->GetAccessLevel() > retVal.accessLevel){
			retVal.accessLevel = sharePtr->GetAccessLevel();
		}

		if (!retVal.contractIds.contains(contractId)){
			retVal.contractIds.append(contractId);
		}

		retVal.ownerTenantId = sharePtr->GetOwnerTenantId();
		retVal.ownerTenantName = sharePtr->GetOwnerTenantName();
	}

	return retVal;
}


bool CDocumentShareManagerComp::IsShareEffective(const IDocumentShareInfo& share, const QByteArray& tenantId) const
{
	const bool isOwner = share.GetOwnerTenantId() == tenantId;
	if (tenantId.isEmpty() || share.GetContractId().isEmpty() || (!isOwner && share.GetTargetTenantId() != tenantId)){
		return false;
	}

	if (share.GetStatus() != IDocumentShareInfo::DSS_ACTIVE || (share.GetValidUntil().isValid() && share.GetValidUntil() <= QDateTime::currentDateTimeUtc())){
		return false;
	}

	// A link of a contract binds both of its organizations, so either of them tells it
	const QByteArray partnerTenantId = isOwner ? share.GetTargetTenantId() : share.GetOwnerTenantId();

	return GetEffectiveShareKeys(tenantId).contains(MakeShareKey(partnerTenantId, share.GetContractId()));
}


int CDocumentShareManagerComp::RemoveUnrelatedShares(const QByteArray& tenantId)
{
	RelatedTenantsCacheItem effective;

	return ReadRelatedTenants(tenantId, effective);
}


int CDocumentShareManagerComp::GetSharesRevision() const
{
	return m_sharesRevision;
}


// protected methods

// reimplemented (istd::IChangeable)

void CDocumentShareManagerComp::OnEndChanges(const ChangeSet& changeSet)
{
	// The contracts or the shares changed: the effective ones are read again, the lists computed from them are outdated
	{
		QMutexLocker locker(&m_relatedTenantsCacheMutex);
		m_relatedTenantsCache.clear();
	}

	++m_sharesRevision;

	istd::IChangeable::OnEndChanges(changeSet);
}


// private methods

bool CDocumentShareManagerComp::CheckShareParties(
			const QByteArray& ownerTenantId,
			const QByteArray& targetTenantId,
			QByteArray& contractId,
			QString& ownerTenantName,
			QString& targetTenantName,
			QString& errorMessage) const
{
	if (ownerTenantId.isEmpty() || targetTenantId.isEmpty()){
		errorMessage = QStringLiteral("Document, owner organization and target organization are required");

		return false;
	}

	if (ownerTenantId == targetTenantId){
		errorMessage = QStringLiteral("A document cannot be shared with its own organization");

		return false;
	}

	bool isRelationshipRead = false;
	const RelatedTenantInfos relatedTenants = m_relationshipProviderCompPtr->GetRelatedTenants(ownerTenantId, *m_productIdAttrPtr, &ownerTenantName, &isRelationshipRead);
	bool isRelated = false;
	QByteArrayList sharingContractIds;
	for (const RelatedTenantInfo& relatedTenant : relatedTenants){
		if (relatedTenant.tenantId == targetTenantId){
			targetTenantName = relatedTenant.tenantName;
			isRelated = true;
			sharingContractIds = relatedTenant.sharingContractIds;
			break;
		}
	}

	if (!isRelationshipRead){
		errorMessage = QStringLiteral("The contracts of the organization could not be read. Try again.");
	}
	else if (!isRelated){
		errorMessage = QStringLiteral("The organizations have no concluded contract");
	}
	else if (sharingContractIds.isEmpty()){
		errorMessage = QStringLiteral("No contract in force allows the organizations to share documents");
	}
	else if (!contractId.isEmpty() && !sharingContractIds.contains(contractId)){
		errorMessage = QStringLiteral("The contract is not in force or does not allow to share documents");
	}
	else if (contractId.isEmpty()){
		// A request that names no contract yet: the share is made under the first contract of the two allowing it
		contractId = sharingContractIds.first();
	}

	return errorMessage.isEmpty();
}


bool CDocumentShareManagerComp::IsDistributedTo(int distributionMode, const QByteArrayList& groupIds, const ITenantFilterParam& tenantFilter)
{
	// The owner of the organization and the superuser see every received document
	if (!tenantFilter.IsGroupRestrictionEnabled()){
		return true;
	}

	switch (distributionMode){
	case IDocumentShareInfo::DDM_ALL_MEMBERS:
		return true;
	case IDocumentShareInfo::DDM_GROUPS:
		for (const QByteArray& groupId : groupIds){
			if (tenantFilter.GetUserGroupIds().contains(groupId)){
				return true;
			}
		}
		return false;
	case IDocumentShareInfo::DDM_UNDISTRIBUTED:
		return tenantFilter.IsShareDistributor();
	}

	return false;
}


ContractShareDistribution CDocumentShareManagerComp::GetKeyDistribution(const RelatedTenantsCacheItem& effective, const QByteArray& shareKey) const
{
	const auto iter = effective.distributions.constFind(shareKey);
	if (iter != effective.distributions.constEnd()){
		return *iter;
	}

	ContractShareDistribution retVal;
	retVal.distributionMode = *m_defaultDistributionModeAttrPtr == IDocumentShareInfo::DDM_UNDISTRIBUTED
				? IDocumentShareInfo::DDM_UNDISTRIBUTED
				: IDocumentShareInfo::DDM_ALL_MEMBERS;

	return retVal;
}


int CDocumentShareManagerComp::ReadRelatedTenants(const QByteArray& tenantId, RelatedTenantsCacheItem& effective) const
{
	effective = RelatedTenantsCacheItem();
	if (tenantId.isEmpty()){
		return 0;
	}

	const qint64 now = QDateTime::currentMSecsSinceEpoch();
	{
		QMutexLocker locker(&m_relatedTenantsCacheMutex);
		auto cacheIter = m_relatedTenantsCache.constFind(tenantId);
		if (cacheIter != m_relatedTenantsCache.constEnd() && cacheIter->expiresAt > now){
			effective = *cacheIter;

			return 0;
		}
	}

	bool isRead = false;
	const RelatedTenantInfos relatedTenants = m_relationshipProviderCompPtr->GetRelatedTenants(tenantId, *m_productIdAttrPtr, nullptr, &isRead);

	// An unreadable answer is not an ended contract; the requester gets no shares, without affecting the others
	if (!isRead){
		return 0;
	}

	// A share without a contract grants nothing, so the effective ones do not wait for the binding;
	// a binding that failed is tried again by the next request
	int changedCount = 0;
	const bool isBound = BindUnboundShares(tenantId, relatedTenants, changedCount);

	RelatedTenantsCacheItem cacheItem;
	cacheItem.expiresAt = now + qint64(qMax(0, *m_relationshipCacheTimeoutAttrPtr)) * 1000;
	for (const RelatedTenantInfo& relatedTenant : relatedTenants){
		if (relatedTenant.sharingContractIds.isEmpty()){
			continue;
		}

		cacheItem.ownerTenantIds << relatedTenant.tenantId;
		for (const QByteArray& contractId : relatedTenant.sharingContractIds){
			cacheItem.shareKeys << MakeShareKey(relatedTenant.tenantId, contractId);
		}

		for (const ContractShareDistribution& distribution : relatedTenant.sharingDistributions){
			cacheItem.distributions.insert(MakeShareKey(relatedTenant.tenantId, distribution.contractId), distribution);
		}
	}

	if (isBound){
		QMutexLocker locker(&m_relatedTenantsCacheMutex);
		m_relatedTenantsCache.insert(tenantId, cacheItem);
	}

	effective = cacheItem;

	return changedCount;
}


bool CDocumentShareManagerComp::BindUnboundShares(const QByteArray& tenantId, const RelatedTenantInfos& relatedTenants, int& changedCount) const
{
	changedCount = 0;

	bool isOutgoingRead = false;
	bool isIncomingRead = false;
	const DocumentShares shares = FindShares("OwnerTenantId", tenantId, &isOutgoingRead) + FindShares("TargetTenantId", tenantId, &isIncomingRead);
	if (!isOutgoingRead || !isIncomingRead){
		SendErrorMessage(0, QStringLiteral("The document shares of tenant '%1' could not be read completely").arg(QString::fromUtf8(tenantId)), "CDocumentShareManagerComp");

		return false;
	}

	QHash<QByteArray, RelatedTenantInfo> relatedByTenant;
	for (const RelatedTenantInfo& relatedTenant : relatedTenants){
		relatedByTenant.insert(relatedTenant.tenantId, relatedTenant);
	}

	CDocumentShareManagerComp* self = const_cast<CDocumentShareManagerComp*>(this);

	bool retVal = true;
	QByteArrayList removedShareIds;
	QByteArrayList boundShareIds;
	for (const IDocumentShareInfoSharedPtr& sharePtr : shares){
		const bool isOwner = sharePtr->GetOwnerTenantId() == tenantId;
		if (!sharePtr->GetContractId().isEmpty() || (!isOwner && sharePtr->GetTargetTenantId() != tenantId)){
			continue;
		}

		if (removedShareIds.contains(sharePtr->GetShareId()) || boundShareIds.contains(sharePtr->GetShareId())){
			continue;
		}

		const QByteArray partnerTenantId = isOwner ? sharePtr->GetTargetTenantId() : sharePtr->GetOwnerTenantId();
		const auto relatedIter = relatedByTenant.constFind(partnerTenantId);
		QByteArray contractId;
		if (relatedIter != relatedByTenant.constEnd()){
			contractId = !relatedIter->sharingContractIds.isEmpty()
						? relatedIter->sharingContractIds.first()
						: relatedIter->relatedContractIds.value(0);
		}

		if (contractId.isEmpty()){
			removedShareIds << sharePtr->GetShareId();

			continue;
		}

		IDocumentShareInfoUniquePtr boundSharePtr = m_shareFactoryCompPtr.CreateInstance();
		if (!boundSharePtr.IsValid() || !boundSharePtr->CopyFrom(*sharePtr)){
			retVal = false;

			continue;
		}

		boundSharePtr->SetContractId(contractId);
		if (!self->StoreShare(*boundSharePtr, false)){
			SendErrorMessage(0, QStringLiteral("The document share '%1' could not be bound to the contract '%2'").arg(QString::fromUtf8(sharePtr->GetShareId()), QString::fromUtf8(contractId)), "CDocumentShareManagerComp");
			retVal = false;

			continue;
		}

		boundShareIds << sharePtr->GetShareId();
	}

	if (!removedShareIds.isEmpty()){
		if (!self->RemoveShares(removedShareIds)){
			SendErrorMessage(0, QStringLiteral("Unable to remove %1 document shares of tenant '%2' without a contract").arg(QString::number(removedShareIds.size()), QString::fromUtf8(tenantId)), "CDocumentShareManagerComp");

			return false;
		}
	}

	changedCount = imtbase::narrow_cast<int>(boundShareIds.size() + removedShareIds.size());
	if (changedCount > 0){
		SendInfoMessage(0, QStringLiteral("Bound %1 and removed %2 document shares of tenant '%3' made before the shares were bound to the contracts")
					.arg(QString::number(boundShareIds.size()), QString::number(removedShareIds.size()), QString::fromUtf8(tenantId)), "CDocumentShareManagerComp");
	}

	return retVal;
}


DocumentShares CDocumentShareManagerComp::FindShares(const QByteArray& fieldId, const QByteArray& value, bool* isReadPtr) const
{
	DocumentShares retVal;
	if (isReadPtr != nullptr){
		*isReadPtr = value.isEmpty();
	}

	if (value.isEmpty()){
		return retVal;
	}

	imtbase::IComplexCollectionFilter::FilterExpression filterExpr;
	filterExpr.fieldFilters << imtbase::IComplexCollectionFilter::FieldFilter(fieldId, QString::fromUtf8(value));

	imtbase::CComplexCollectionFilter complexFilter;
	complexFilter.SetFilterExpression(filterExpr);

	iprm::CParamsSet filterParams;
	filterParams.SetEditableParameter("ComplexFilter", &complexFilter);

	istd::TDelPtr<imtbase::IObjectCollectionIterator> iteratorPtr(
				m_shareCollectionCompPtr->CreateObjectCollectionIterator(QByteArray(), 0, -1, &filterParams));
	if (!iteratorPtr.IsValid()){
		return retVal;
	}

	bool isRead = true;
	while (iteratorPtr->Next()){
		imtbase::IObjectCollection::DataPtr dataPtr;
		const IDocumentShareInfo* storedSharePtr = iteratorPtr->GetObjectData(dataPtr) ? dynamic_cast<const IDocumentShareInfo*>(dataPtr.GetPtr()) : nullptr;
		if (storedSharePtr == nullptr){
			isRead = false;
			continue;
		}

		IDocumentShareInfoUniquePtr sharePtr = m_shareFactoryCompPtr.CreateInstance();
		if (!sharePtr.IsValid() || !sharePtr->CopyFrom(*storedSharePtr)){
			isRead = false;
			continue;
		}

		retVal.append(IDocumentShareInfoSharedPtr::CreateFromUnique(std::move(sharePtr)));
	}

	if (isReadPtr != nullptr){
		*isReadPtr = isRead;
	}

	return retVal;
}


bool CDocumentShareManagerComp::StoreShare(const IDocumentShareInfo& shareInfo, bool isNew)
{
	const ChangeSet changeSet = CreateSharesChangeSet({shareInfo.GetEntityId()});
	istd::CChangeNotifier changeNotifier(this, &changeSet);

	bool retVal = false;
	if (!isNew){
		retVal = m_shareCollectionCompPtr->SetObjectData(shareInfo.GetShareId(), shareInfo);
	}
	else{
		const QByteArray storedId = m_shareCollectionCompPtr->InsertNewObject(
					"DocumentShare",
					shareInfo.GetEntityName(),
					QString(),
					&shareInfo,
					shareInfo.GetShareId());
		retVal = !storedId.isEmpty();
	}

	++m_sharesRevision;

	return retVal;
}


bool CDocumentShareManagerComp::ChangeShares(const QByteArrayList& shareIds, const ShareChange& change)
{
	QMutexLocker batchLocker(&m_batchMutex);

	// Every share is read before any is stored, so a share that cannot be read changes nothing
	DocumentShares previousShares;
	DocumentShares changedShares;
	QByteArrayList readIds;
	QByteArrayList entityIds;
	const QDateTime now = QDateTime::currentDateTimeUtc();
	for (const QByteArray& shareId : shareIds){
		if (readIds.contains(shareId)){
			continue;
		}

		readIds.append(shareId);

		IDocumentShareInfoUniquePtr sharePtr = GetShare(shareId);
		IDocumentShareInfoUniquePtr previousPtr = m_shareFactoryCompPtr.CreateInstance();
		if (!sharePtr.IsValid() || !previousPtr.IsValid() || !previousPtr->CopyFrom(*sharePtr)){
			return false;
		}

		if (change(*sharePtr)){
			sharePtr->SetUpdatedAt(now);
			if (!entityIds.contains(sharePtr->GetEntityId())){
				entityIds.append(sharePtr->GetEntityId());
			}

			previousShares.append(IDocumentShareInfoSharedPtr::CreateFromUnique(std::move(previousPtr)));
			changedShares.append(IDocumentShareInfoSharedPtr::CreateFromUnique(std::move(sharePtr)));
		}
	}

	if (changedShares.isEmpty()){
		return true;
	}

	const bool isTransactionUsed = m_transactionManagerCompPtr.IsValid() && m_transactionManagerCompPtr->StartTransaction();
	if (m_transactionManagerCompPtr.IsValid() && !isTransactionUsed){
		SendWarningMessage(0, QStringLiteral("The transaction of the document shares could not be started, a failed change is taken back share by share"), "CDocumentShareManagerComp");
	}

	int storedCount = 0;
	for (const IDocumentShareInfoSharedPtr& sharePtr : std::as_const(changedShares)){
		if (!StoreShare(*sharePtr, false)){
			break;
		}

		++storedCount;
	}

	const bool isStored = storedCount == changedShares.size();
	if (isTransactionUsed){
		if (isStored && m_transactionManagerCompPtr->EndTransaction()){
			return true;
		}

		m_transactionManagerCompPtr->CancelTransaction();
	}
	else if (isStored){
		return true;
	}
	else{
		for (int i = 0; i < storedCount; ++i){
			if (!StoreShare(*previousShares[i], false)){
				SendErrorMessage(0, QStringLiteral("The document share '%1' of a failed change could not be taken back").arg(QString::fromUtf8(previousShares[i]->GetShareId())), "CDocumentShareManagerComp");
			}
		}
	}

	// The lists showing the documents read the shares again
	const ChangeSet changeSet = CreateSharesChangeSet(entityIds);
	istd::CChangeNotifier changeNotifier(this, &changeSet);

	return false;
}


istd::IChangeable::ChangeSet CDocumentShareManagerComp::CreateSharesChangeSet(const QByteArrayList& entityIds)
{
	ChangeSet retVal(CF_DOCUMENT_SHARES_CHANGED);
	retVal.SetChangeInfo(CN_SHARED_ENTITIES, QVariant::fromValue(entityIds));

	return retVal;
}

} // namespace imtauth


