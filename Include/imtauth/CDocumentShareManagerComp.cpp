// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauth/CDocumentShareManagerComp.h>


// Qt includes
#include <QtCore/QDateTime>
#include <QtCore/QHash>
#include <QtCore/QUuid>

// ACF includes
#include <ilog/CMessageContainer.h>
#include <iprm/CTextParam.h>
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

QByteArray CDocumentShareManagerComp::ShareDocument(const IDocumentShareInfo& shareInfo, QString* errorMessagePtr, imtbase::TenantType ownerTenantType)
{
	QString errorMessage;
	// A user is named by the request; an organization by its contracts
	QString ownerTenantName = ownerTenantType == imtbase::TT_USER ? shareInfo.GetOwnerTenantName() : QString();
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
		CheckShareParties(ownerTenantId, ownerTenantType, targetTenantId, contractId, ownerTenantName, targetTenantName, errorMessage);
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

		// The user gives it again while bound by the contract: the suspension ends
		if (ownerTenantType == imtbase::TT_USER && storedPtr->GetStatus() == IDocumentShareInfo::DSS_SUSPENDED){
			storedPtr->SetStatus(IDocumentShareInfo::DSS_ACTIVE);
		}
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


QByteArrayList CDocumentShareManagerComp::ShareDocuments(const DocumentShares& shares, QString* errorMessagePtr, imtbase::TenantType ownerTenantType)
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
		const QByteArray shareId = ShareDocument(*sharePtr, errorMessagePtr, ownerTenantType);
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


bool CDocumentShareManagerComp::CanShare(
			const QByteArray& ownerTenantId,
			const QByteArray& targetTenantId,
			const QByteArray& contractId,
			QString* errorMessagePtr,
			imtbase::TenantType ownerTenantType) const
{
	QByteArray checkedContractId = contractId;
	QString ownerTenantName;
	QString targetTenantName;
	QString errorMessage;
	if (CheckShareParties(ownerTenantId, ownerTenantType, targetTenantId, checkedContractId, ownerTenantName, targetTenantName, errorMessage)){
		return true;
	}

	if (errorMessagePtr != nullptr){
		*errorMessagePtr = errorMessage;
	}

	return false;
}


QList<ContractTitle> CDocumentShareManagerComp::GetAudienceContractTitles(const QByteArray& tenantId, bool* isReadPtr) const
{
	QList<ContractTitle> retVal;
	if (isReadPtr != nullptr){
		*isReadPtr = false;
	}

	if (tenantId.isEmpty()){
		return retVal;
	}

	for (const AudienceSharingContract& contract : m_relationshipProviderCompPtr->GetAudienceSharingContracts(tenantId, *m_productIdAttrPtr, isReadPtr)){
		retVal.append(contract.title);
	}

	return retVal;
}


RelatedTenantInfos CDocumentShareManagerComp::GetShareTargets(const QByteArray& ownerTenantId, bool* isReadPtr, imtbase::TenantType ownerTenantType) const
{
	RelatedTenantInfos retVal;
	if (isReadPtr != nullptr){
		*isReadPtr = false;
	}

	if (ownerTenantId.isEmpty()){
		return retVal;
	}

	// A user gives documents to the organizations whose contracts with people bind it now
	if (ownerTenantType == imtbase::TT_USER){
		return m_relationshipProviderCompPtr->GetPersonalShareTargets(ownerTenantId, *m_productIdAttrPtr, QByteArray(), isReadPtr);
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
	// A document of a user the contract does not bind now is accepted as suspended
	QSet<QByteArray> unboundShareIds;
	if (status == IDocumentShareInfo::DSS_ACTIVE && !FindUnboundUserShares(shareIds, unboundShareIds)){
		return false;
	}

	return ChangeShares(shareIds, [status, &unboundShareIds](IDocumentShareInfo& share){
		const IDocumentShareInfo::ShareStatus newStatus = unboundShareIds.contains(share.GetShareId()) ? IDocumentShareInfo::DSS_SUSPENDED : status;
		if (share.GetStatus() == newStatus){
			return false;
		}

		share.SetStatus(newStatus);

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


bool CDocumentShareManagerComp::ListShares(const DocumentShareListRequest& request, DocumentShareListPage& page) const
{
	page = DocumentShareListPage();
	if (request.tenantId.isEmpty()){
		return false;
	}

	// The conditions of the list are made by the delegate of the shares (CDocumentShareDbDelegateComp)
	iprm::CParamsSet filterParams;
	iprm::CTextParam tenantParam;
	tenantParam.SetText(QString::fromUtf8(request.tenantId));
	filterParams.SetEditableParameter("ShareListTenantId", &tenantParam);
	iprm::CTextParam directionParam;
	directionParam.SetText(request.isIncoming ? QStringLiteral("Incoming") : QStringLiteral("Outgoing"));
	filterParams.SetEditableParameter("ShareListDirection", &directionParam);
	iprm::CTextParam contractParam;
	contractParam.SetText(QString::fromUtf8(request.contractId));
	filterParams.SetEditableParameter("ShareListContractId", &contractParam);
	iprm::CTextParam textParam;
	textParam.SetText(request.text);
	filterParams.SetEditableParameter("ShareListText", &textParam);

	// The newest first; the ID keeps the order of the pages stable
	imtbase::IComplexCollectionFilter::FieldMetaInfo descending;
	descending.flags = imtbase::IComplexCollectionFilter::SO_SORT;
	descending.sortingOrder = imtbase::IComplexCollectionFilter::SO_DESC;
	imtbase::IComplexCollectionFilter::FieldMetaInfo ascending;
	ascending.flags = imtbase::IComplexCollectionFilter::SO_SORT;
	ascending.sortingOrder = imtbase::IComplexCollectionFilter::SO_ASC;
	imtbase::CComplexCollectionFilter sortFilter;
	sortFilter.SetFields({
				imtbase::IComplexCollectionFilter::FieldInfo(QByteArrayLiteral("CreatedAt"), descending),
				imtbase::IComplexCollectionFilter::FieldInfo(QByteArrayLiteral("Id"), ascending)});
	filterParams.SetEditableParameter("ComplexFilter", &sortFilter);

	ilog::CMessageContainer readErrors;
	page.totalCount = m_shareCollectionCompPtr->GetElementsCount(&filterParams, &readErrors);
	if (page.totalCount < 0 || readErrors.GetWorstCategory() >= istd::IInformationProvider::IC_ERROR){
		page.totalCount = 0;

		return false;
	}

	if (request.count == 0){
		return true;
	}

	return ReadShares(qMax(0, request.offset), request.count, filterParams, page.shares);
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

	// A user receives nothing: only the contracts its own documents are given under count
	const bool isUser = tenantFilter.GetTenantType() == imtbase::TT_USER;
	RelatedTenantsCacheItem effective;
	if (!isUser){
		ReadRelatedTenants(tenantId, effective);
	}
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

		// Given by an organization, or by a user under a contract with people of the tenant
		QByteArray shareKey = MakeShareKey(sharePtr->GetOwnerTenantId(), contractId);
		if (!effective.shareKeys.contains(shareKey)){
			shareKey = MakeUserShareKey(contractId);
		}

		if (		isUser ||
					sharePtr->GetTargetTenantId() != tenantId ||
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


bool CDocumentShareManagerComp::IsShareEffective(const IDocumentShareInfo& share, const QByteArray& tenantId, imtbase::TenantType tenantType) const
{
	const bool isOwner = share.GetOwnerTenantId() == tenantId;
	if (tenantId.isEmpty() || share.GetContractId().isEmpty() || (!isOwner && share.GetTargetTenantId() != tenantId)){
		return false;
	}

	if (share.GetStatus() != IDocumentShareInfo::DSS_ACTIVE || (share.GetValidUntil().isValid() && share.GetValidUntil() <= QDateTime::currentDateTimeUtc())){
		return false;
	}

	// A user gives documents and receives none. It is no member of the organization and does not read its contracts:
	// the contracts with people that bind the user now tell it
	if (tenantType == imtbase::TT_USER){
		return isOwner && GetPersonalShareKeys(tenantId).contains(MakeShareKey(share.GetTargetTenantId(), share.GetContractId()));
	}

	// A link of a contract binds both of its organizations, so either of them tells it
	const QByteArray partnerTenantId = isOwner ? share.GetTargetTenantId() : share.GetOwnerTenantId();
	const QByteArrayList shareKeys = GetEffectiveShareKeys(tenantId);
	if (shareKeys.contains(MakeShareKey(partnerTenantId, share.GetContractId()))){
		return true;
	}

	// A document a user gave under a contract with people of the organization
	return !isOwner && shareKeys.contains(MakeUserShareKey(share.GetContractId()));
}


int CDocumentShareManagerComp::RemoveUnrelatedShares(const QByteArray& tenantId)
{
	// Asked when the shares are shown: they follow the contracts as they are now, not as they were read a while ago
	RelatedTenantsCacheItem effective;

	return ReadRelatedTenants(tenantId, effective, false);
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
			imtbase::TenantType ownerTenantType,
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

	// A user gives documents only under the contracts with people that bind it now; the provider checks the binding
	const bool isUser = ownerTenantType == imtbase::TT_USER;
	bool isRelationshipRead = false;
	const RelatedTenantInfos relatedTenants = isUser
				? m_relationshipProviderCompPtr->GetPersonalShareTargets(ownerTenantId, *m_productIdAttrPtr, QByteArray(), &isRelationshipRead)
				: m_relationshipProviderCompPtr->GetRelatedTenants(ownerTenantId, *m_productIdAttrPtr, &ownerTenantName, &isRelationshipRead);
	bool isRelated = false;
	QByteArrayList sharingContractIds;
	for (const RelatedTenantInfo& relatedTenant : relatedTenants){
		// An organization without a name is one the user may not know about
		if (relatedTenant.tenantId == targetTenantId && !relatedTenant.tenantName.isEmpty()){
			targetTenantName = relatedTenant.tenantName;
			isRelated = true;
			sharingContractIds = relatedTenant.sharingContractIds;
			break;
		}
	}

	if (!isRelationshipRead){
		errorMessage = isUser
					? QStringLiteral("The contracts of the user could not be read. Try again.")
					: QStringLiteral("The contracts of the organization could not be read. Try again.");
	}
	else if (!isRelated){
		errorMessage = isUser
					? QStringLiteral("No contract in force binds the user to the organization")
					: QStringLiteral("The organizations have no concluded contract");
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


int CDocumentShareManagerComp::ReadRelatedTenants(const QByteArray& tenantId, RelatedTenantsCacheItem& effective, bool isCacheUsed) const
{
	effective = RelatedTenantsCacheItem();
	if (tenantId.isEmpty()){
		return 0;
	}

	const qint64 now = QDateTime::currentMSecsSinceEpoch();
	if (isCacheUsed){
		QMutexLocker locker(&m_relatedTenantsCacheMutex);
		const RelatedTenantsCacheItem* cachedPtr = m_relatedTenantsCache.object(tenantId);
		if (cachedPtr != nullptr && cachedPtr->expiresAt > now){
			effective = *cachedPtr;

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

	// The contracts with people of the tenant in force: one key for the documents of all their users.
	// Without them the documents of the users give nothing for a while; the contracts of the organizations still work
	bool isAudienceRead = false;
	const AudienceSharingContracts audienceContracts = m_relationshipProviderCompPtr->GetAudienceSharingContracts(tenantId, *m_productIdAttrPtr, &isAudienceRead);
	for (const AudienceSharingContract& contract : audienceContracts){
		const QByteArray shareKey = MakeUserShareKey(contract.title.contractId);
		cacheItem.shareKeys << shareKey;
		if (!contract.distribution.contractId.isEmpty()){
			cacheItem.distributions.insert(shareKey, contract.distribution);
		}
	}

	cacheItem.isComplete = isAudienceRead;
	if (isAudienceRead){
		ReconcileAudienceShares(tenantId, audienceContracts);
	}

	if (isBound){
		QMutexLocker locker(&m_relatedTenantsCacheMutex);
		m_relatedTenantsCache.insert(tenantId, new RelatedTenantsCacheItem(cacheItem));
	}

	effective = cacheItem;

	return changedCount;
}


QByteArrayList CDocumentShareManagerComp::GetPersonalShareKeys(const QByteArray& userId) const
{
	// Kept with the ones of the organizations: the prefix keeps a user apart from an organization
	const QByteArray cacheKey = QByteArrayLiteral("user:") + userId;
	const qint64 now = QDateTime::currentMSecsSinceEpoch();
	{
		QMutexLocker locker(&m_relatedTenantsCacheMutex);
		const RelatedTenantsCacheItem* cachedPtr = m_relatedTenantsCache.object(cacheKey);
		if (cachedPtr != nullptr && cachedPtr->expiresAt > now){
			return cachedPtr->shareKeys;
		}
	}

	// An unreadable answer makes no share effective and is not kept
	bool isRead = false;
	const RelatedTenantInfos targets = m_relationshipProviderCompPtr->GetPersonalShareTargets(userId, *m_productIdAttrPtr, QByteArray(), &isRead);
	if (!isRead){
		return QByteArrayList();
	}

	RelatedTenantsCacheItem cacheItem;
	cacheItem.expiresAt = now + qint64(qMax(0, *m_relationshipCacheTimeoutAttrPtr)) * 1000;
	cacheItem.isComplete = true;
	for (const RelatedTenantInfo& target : targets){
		for (const QByteArray& contractId : target.sharingContractIds){
			cacheItem.shareKeys << MakeShareKey(target.tenantId, contractId);
		}
	}

	QMutexLocker locker(&m_relatedTenantsCacheMutex);
	m_relatedTenantsCache.insert(cacheKey, new RelatedTenantsCacheItem(cacheItem));

	return cacheItem.shareKeys;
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


void CDocumentShareManagerComp::ReconcileAudienceShares(const QByteArray& tenantId, const AudienceSharingContracts& contracts) const
{
	QHash<QByteArray, AudienceState> previousStates;
	{
		QMutexLocker locker(&m_audienceStatesMutex);
		previousStates = m_audienceStates.value(tenantId);
	}

	// A contract no longer in force is forgotten: its documents give nothing, and they are gone through once it is in force again
	QHash<QByteArray, AudienceState> states;
	for (const AudienceSharingContract& contract : contracts){
		const QByteArray contractId = contract.title.contractId;
		AudienceState state;
		state.revision = contract.audienceRevision;
		state.isAcceptanceRequired = contract.isAcceptanceRequired;

		const auto previousIter = previousStates.constFind(contractId);
		const bool isUnchanged = previousIter != previousStates.constEnd()
					&& previousIter->revision == state.revision
					&& previousIter->isAcceptanceRequired == state.isAcceptanceRequired;
		if (isUnchanged || ReconcileContractShares(tenantId, contractId)){
			states.insert(contractId, state);
		}
	}

	QMutexLocker locker(&m_audienceStatesMutex);
	if (states.isEmpty()){
		m_audienceStates.remove(tenantId);
	}
	else{
		m_audienceStates.insert(tenantId, states);
	}
}


bool CDocumentShareManagerComp::ReconcileContractShares(const QByteArray& tenantId, const QByteArray& contractId) const
{
	CDocumentShareManagerComp* self = const_cast<CDocumentShareManagerComp*>(this);

	// Whether each owner is bound, asked once
	QHash<QByteArray, bool> boundByUser;
	int suspendedCount = 0;
	int resumedCount = 0;
	bool retVal = true;
	for (int offset = 0;; offset += s_audiencePortionSize){
		DocumentShares readShares;
		if (!ReadContractShares(tenantId, contractId, offset, s_audiencePortionSize, readShares)){
			SendErrorMessage(0, QStringLiteral("The documents given to tenant '%1' under the contract '%2' could not be read").arg(QString::fromUtf8(tenantId), QString::fromUtf8(contractId)), "CDocumentShareManagerComp");

			return false;
		}

		// Only the shares of the two, whatever a collection without the conditions of the list gives
		DocumentShares shares;
		for (const IDocumentShareInfoSharedPtr& sharePtr : std::as_const(readShares)){
			if (sharePtr->GetTargetTenantId() == tenantId && sharePtr->GetContractId() == contractId){
				shares.append(sharePtr);
			}
		}

		// A pending or declined share waits for the decision of the organization, which checks the owner then
		QByteArrayList userIds;
		QSet<QByteArray> portionUserIds;
		for (const IDocumentShareInfoSharedPtr& sharePtr : std::as_const(shares)){
			const IDocumentShareInfo::ShareStatus status = sharePtr->GetStatus();
			const QByteArray userId = sharePtr->GetOwnerTenantId();
			if (		(status == IDocumentShareInfo::DSS_ACTIVE || status == IDocumentShareInfo::DSS_SUSPENDED) &&
						!boundByUser.contains(userId) &&
						!portionUserIds.contains(userId)){
				portionUserIds.insert(userId);
				userIds.append(userId);
			}
		}

		if (!userIds.isEmpty()){
			QByteArrayList boundUserIds;
			if (!m_relationshipProviderCompPtr->FilterBoundAudience(tenantId, *m_productIdAttrPtr, contractId, userIds, boundUserIds)){
				SendErrorMessage(0, QStringLiteral("The people of the contract '%1' could not be read").arg(QString::fromUtf8(contractId)), "CDocumentShareManagerComp");

				return false;
			}

			const QSet<QByteArray> boundSet(boundUserIds.cbegin(), boundUserIds.cend());
			for (const QByteArray& userId : std::as_const(userIds)){
				boundByUser.insert(userId, boundSet.contains(userId));
			}
		}

		QByteArrayList suspendedIds;
		QByteArrayList resumedIds;
		for (const IDocumentShareInfoSharedPtr& sharePtr : std::as_const(shares)){
			const bool isBound = boundByUser.value(sharePtr->GetOwnerTenantId(), true);
			if (sharePtr->GetStatus() == IDocumentShareInfo::DSS_ACTIVE && !isBound){
				suspendedIds.append(sharePtr->GetShareId());
			}
			else if (sharePtr->GetStatus() == IDocumentShareInfo::DSS_SUSPENDED && isBound){
				resumedIds.append(sharePtr->GetShareId());
			}
		}

		// The status is read again: a decision of the organization made meanwhile stays
		if (!suspendedIds.isEmpty() && !self->ChangeShares(suspendedIds, [](IDocumentShareInfo& share){
			if (share.GetStatus() != IDocumentShareInfo::DSS_ACTIVE){
				return false;
			}

			share.SetStatus(IDocumentShareInfo::DSS_SUSPENDED);

			return true;
		})){
			retVal = false;
		}
		else{
			suspendedCount += imtbase::narrow_cast<int>(suspendedIds.size());
		}

		if (!resumedIds.isEmpty() && !self->ChangeShares(resumedIds, [](IDocumentShareInfo& share){
			if (share.GetStatus() != IDocumentShareInfo::DSS_SUSPENDED){
				return false;
			}

			share.SetStatus(IDocumentShareInfo::DSS_ACTIVE);

			return true;
		})){
			retVal = false;
		}
		else{
			resumedCount += imtbase::narrow_cast<int>(resumedIds.size());
		}

		if (readShares.size() < s_audiencePortionSize){
			break;
		}
	}

	if (!retVal){
		SendErrorMessage(0, QStringLiteral("The documents of the users of the contract '%1' could not be suspended or resumed").arg(QString::fromUtf8(contractId)), "CDocumentShareManagerComp");
	}
	else if (suspendedCount > 0 || resumedCount > 0){
		SendInfoMessage(0, QStringLiteral("Suspended %1 and resumed %2 documents of the users of the contract '%3'")
					.arg(QString::number(suspendedCount), QString::number(resumedCount), QString::fromUtf8(contractId)), "CDocumentShareManagerComp");
	}

	return retVal;
}


bool CDocumentShareManagerComp::ReadContractShares(const QByteArray& tenantId, const QByteArray& contractId, int offset, int count, DocumentShares& shares) const
{
	// The conditions are the ones of the list of the received shares (CDocumentShareDbDelegateComp)
	iprm::CParamsSet filterParams;
	iprm::CTextParam tenantParam;
	tenantParam.SetText(QString::fromUtf8(tenantId));
	filterParams.SetEditableParameter("ShareListTenantId", &tenantParam);
	iprm::CTextParam directionParam;
	directionParam.SetText(QStringLiteral("Incoming"));
	filterParams.SetEditableParameter("ShareListDirection", &directionParam);
	iprm::CTextParam contractParam;
	contractParam.SetText(QString::fromUtf8(contractId));
	filterParams.SetEditableParameter("ShareListContractId", &contractParam);

	// The order of the IDs keeps the portions apart while their statuses change
	imtbase::IComplexCollectionFilter::FieldMetaInfo ascending;
	ascending.flags = imtbase::IComplexCollectionFilter::SO_SORT;
	ascending.sortingOrder = imtbase::IComplexCollectionFilter::SO_ASC;
	imtbase::CComplexCollectionFilter sortFilter;
	sortFilter.SetFields({imtbase::IComplexCollectionFilter::FieldInfo(QByteArrayLiteral("Id"), ascending)});
	filterParams.SetEditableParameter("ComplexFilter", &sortFilter);

	return ReadShares(offset, count, filterParams, shares);
}


bool CDocumentShareManagerComp::FindUnboundUserShares(const QByteArrayList& shareIds, QSet<QByteArray>& unboundShareIds) const
{
	// The documents of users by the organization and the contract they were given under, then by their owners
	QMap<QPair<QByteArray, QByteArray>, QHash<QByteArray, QByteArrayList>> userShares;
	for (const QByteArray& shareId : shareIds){
		IDocumentShareInfoUniquePtr sharePtr = GetShare(shareId);
		if (!sharePtr.IsValid()){
			return false;
		}

		// Only a contract with people of the organization in force has users; under another one the share gives nothing anyway.
		// Contracts that could not be read tell nothing: a document of a user is not accepted blindly
		const QByteArray contractId = sharePtr->GetContractId();
		const QByteArray targetTenantId = sharePtr->GetTargetTenantId();
		RelatedTenantsCacheItem effective;
		ReadRelatedTenants(targetTenantId, effective);
		if (!effective.isComplete){
			return false;
		}

		if (contractId.isEmpty() || !effective.shareKeys.contains(MakeUserShareKey(contractId))){
			continue;
		}

		userShares[qMakePair(targetTenantId, contractId)][sharePtr->GetOwnerTenantId()].append(shareId);
	}

	for (auto iter = userShares.cbegin(); iter != userShares.cend(); ++iter){
		const QByteArrayList userIds = iter.value().keys();
		for (int index = 0; index < userIds.size(); index += s_audiencePortionSize){
			const QByteArrayList portion = userIds.mid(index, s_audiencePortionSize);
			QByteArrayList boundUserIds;
			if (!m_relationshipProviderCompPtr->FilterBoundAudience(iter.key().first, *m_productIdAttrPtr, iter.key().second, portion, boundUserIds)){
				return false;
			}

			const QSet<QByteArray> boundSet(boundUserIds.cbegin(), boundUserIds.cend());
			for (const QByteArray& userId : portion){
				if (!boundSet.contains(userId)){
					for (const QByteArray& shareId : iter.value().value(userId)){
						unboundShareIds.insert(shareId);
					}
				}
			}
		}
	}

	return true;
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

	const bool isRead = ReadShares(0, -1, filterParams, retVal);
	if (isReadPtr != nullptr){
		*isReadPtr = isRead;
	}

	return retVal;
}


bool CDocumentShareManagerComp::ReadShares(int offset, int count, const iprm::IParamsSet& filterParams, DocumentShares& shares) const
{
	istd::TDelPtr<imtbase::IObjectCollectionIterator> iteratorPtr(
				m_shareCollectionCompPtr->CreateObjectCollectionIterator(QByteArray(), offset, count, &filterParams));
	if (!iteratorPtr.IsValid()){
		return false;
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

		shares.append(IDocumentShareInfoSharedPtr::CreateFromUnique(std::move(sharePtr)));
	}

	return isRead;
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


