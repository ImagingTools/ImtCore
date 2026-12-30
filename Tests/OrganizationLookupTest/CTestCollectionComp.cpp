// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include "CTestCollectionComp.h"


// ACF includes
#include <iprm/IIdParam.h>
#include <iprm/ITextParam.h>
#include <iprm/TParamsPtr.h>
#include <ilog/CMessage.h>

// ImtCore includes
#include <imtbase/imtbase.h>
#include <imtauth/ContractState.h>
#include <imtauth/CDocumentShareInfo.h>
#include <imtauth/CContractInfo.h>
#include <imtauth/CContractEventInfo.h>
#include <imtauth/CContractTypeInfo.h>
#include <imtauth/CContractPartyPrivateInfo.h>
#include <imtauth/CContractMemberAcceptance.h>
#include <imtauth/CProductPermissionSnapshot.h>
#include <imtauth/CPartyRoleInfo.h>
#include <imtauth/CPersonalAccessToken.h>
#include <imtauth/CRole.h>
#include <imtauth/CTenantInfo.h>
#include <imtauth/CTenantInvitation.h>
#include <imtauth/CTenantMembership.h>
#include <imtauth/CUserGroupInfo.h>
#include <imtauth/CUserInfo.h>
#include <imtauth/CUserVerification.h>


// public methods of CTestCollectionComp

QByteArray CTestCollectionComp::AddObject(const QByteArray& typeId, const istd::IChangeable& object, const QByteArray& objectId)
{
	return InsertNewObject(typeId, QString(), QString(), &object, objectId);
}


void CTestCollectionComp::SetFilterSupported(bool isSupported)
{
	m_isFilterSupported = isSupported;
}


void CTestCollectionComp::SetUuidFieldIds(const QSet<QByteArray>& fieldIds)
{
	m_uuidFieldIds = fieldIds;
}


int CTestCollectionComp::GetLoadCount() const
{
	return m_loadCount;
}


void CTestCollectionComp::ResetLoadCount()
{
	m_loadCount = 0;
	m_unfilteredSelectionCount = 0;
	m_selectionCount = 0;
}


int CTestCollectionComp::GetSelectionCount() const
{
	return m_selectionCount;
}


int CTestCollectionComp::GetUnfilteredSelectionCount() const
{
	return m_unfilteredSelectionCount;
}


QSet<QByteArray> CTestCollectionComp::GetUnknownFieldIds() const
{
	QMutexLocker locker(&m_recordMutex);

	return m_unknownFieldIds;
}


QStringList CTestCollectionComp::GetRequestedFilterValues() const
{
	QMutexLocker locker(&m_recordMutex);

	return m_requestedFilterValues;
}


void CTestCollectionComp::SetSelectionFailing(bool isFailing)
{
	m_isSelectionFailing = isFailing;
}


void CTestCollectionComp::SetLoadFailingIds(const QSet<QByteArray>& objectIds)
{
	m_loadFailingIds = objectIds;
}


void CTestCollectionComp::SetWrongTypeIds(const QSet<QByteArray>& objectIds)
{
	m_wrongTypeIds = objectIds;
}


void CTestCollectionComp::SetRemovalFailing(bool isFailing)
{
	m_isRemovalFailing = isFailing;
}


void CTestCollectionComp::SetStoreFailing(bool isFailing)
{
	m_isStoreFailing = isFailing;
}


void CTestCollectionComp::SetFailingStoreId(const QByteArray& objectId)
{
	m_failingStoreId = objectId;
}


void CTestCollectionComp::SetAfterLoadHook(const std::function<void()>& hook)
{
	m_afterLoadHook = hook;
}


void CTestCollectionComp::SetUniqueKeyGetter(const UniqueKeyGetter& getter)
{
	m_uniqueKeyGetter = getter;
}


// reimplemented (imtbase::IObjectCollection)

CTestCollectionComp::Id CTestCollectionComp::InsertNewObject(
			const QByteArray& typeId,
			const QString& name,
			const QString& description,
			const istd::IChangeable* defaultValuePtr,
			const Id& proposedElementId,
			const idoc::IDocumentMetaInfo* dataMetaInfoPtr,
			const idoc::IDocumentMetaInfo* elementMetaInfoPtr,
			const imtbase::IOperationContext* operationContextPtr)
{
	if (defaultValuePtr != nullptr && !IsUnique(*defaultValuePtr, proposedElementId)){
		return Id();
	}

	return BaseClass2::InsertNewObject(typeId, name, description, defaultValuePtr, proposedElementId, dataMetaInfoPtr, elementMetaInfoPtr, operationContextPtr);
}


bool CTestCollectionComp::GetObjectData(const Id& objectId, DataPtr& dataPtr, const iprm::IParamsSet* dataConfigurationPtr) const
{
	++m_loadCount;
	if (m_loadFailingIds.contains(objectId)){
		return false;
	}
	if (m_wrongTypeIds.contains(objectId)){
		dataPtr.FromUnique(istd::IChangeableUniquePtr(new imtauth::CIdentifiableTenantInfo));
		return true;
	}

	const bool retVal = BaseClass2::GetObjectData(objectId, dataPtr, dataConfigurationPtr);
	if (m_afterLoadHook){
		const std::function<void()> hook = m_afterLoadHook;
		m_afterLoadHook = nullptr;
		hook();
	}

	return retVal;
}


bool CTestCollectionComp::RemoveElements(const Ids& elementIds, const imtbase::IOperationContext* operationContextPtr)
{
	if (m_isRemovalFailing){
		return false;
	}

	return BaseClass2::RemoveElements(elementIds, operationContextPtr);
}


bool CTestCollectionComp::SetObjectData(const Id& objectId, const istd::IChangeable& object, CompatibilityMode mode, const imtbase::IOperationContext* operationContextPtr)
{
	if (m_isStoreFailing || (!m_failingStoreId.isEmpty() && objectId == m_failingStoreId) || !IsUnique(object, objectId)){
		return false;
	}

	return BaseClass2::SetObjectData(objectId, object, mode, operationContextPtr);
}


// reimplemented (imtbase::ICollectionInfo)

int CTestCollectionComp::GetElementsCount(const iprm::IParamsSet* selectionParamPtr, ilog::IMessageConsumer* logPtr) const
{
	return GetElementIds(0, -1, selectionParamPtr, logPtr).count();
}


imtbase::ICollectionInfo::Ids CTestCollectionComp::GetElementIds(
			int offset,
			int count,
			const iprm::IParamsSet* selectionParamsPtr,
			ilog::IMessageConsumer* logPtr) const
{
	const Ids allIds = imtbase::CObjectCollectionBase::GetElementIds(0, -1, nullptr, logPtr);
	++m_selectionCount;

	iprm::TParamsPtr<imtbase::IComplexCollectionFilter> complexFilterPtr(selectionParamsPtr, "ComplexFilter", false);
	iprm::TParamsPtr<iprm::IIdParam> parentTenantIdParamPtr(selectionParamsPtr, "ParentTenantId", false);
	if (!complexFilterPtr.IsValid() && !parentTenantIdParamPtr.IsValid()){
		++m_unfilteredSelectionCount;
	}

	if (complexFilterPtr.IsValid()){
		QList<imtbase::IComplexCollectionFilter::FilterExpression> expressions{complexFilterPtr->GetFilterExpression()};
		while (!expressions.isEmpty()){
			const imtbase::IComplexCollectionFilter::FilterExpression expression = expressions.takeFirst();
			for (const imtbase::IComplexCollectionFilter::FieldFilter& fieldFilter : expression.fieldFilters){
				QMutexLocker locker(&m_recordMutex);
				m_requestedFilterValues << fieldFilter.filterValue.toString();
			}
			expressions << expression.filterExpressions;
		}
	}

	if (m_isSelectionFailing){
		if (logPtr != nullptr){
			logPtr->AddMessage(ilog::IMessageConsumer::MessagePtr(new ilog::CMessage(istd::IInformationProvider::IC_ERROR, 0, "Selection failed", "CTestCollectionComp")));
		}

		return Ids();
	}

	if (selectionParamsPtr == nullptr || !m_isFilterSupported){
		return allIds.mid(offset, count);
	}

	if (complexFilterPtr.IsValid() && HasInvalidUuid(complexFilterPtr->GetFilterExpression())){
		return Ids();
	}

	Ids retVal;
	for (const QByteArray& objectId : allIds){
		if (IsSelected(objectId, *selectionParamsPtr)){
			retVal.append(objectId);
		}
	}

	return retVal.mid(offset, count);
}


// protected methods

// reimplemented (imtbase::CObjectCollectionBase)

istd::IChangeableUniquePtr CTestCollectionComp::CreateObjectInstance(const QByteArray& typeId) const
{
	if (typeId == "Contract"){ return new imtauth::CIdentifiableContractInfo; }
	if (typeId == "ContractEvent"){ return new imtauth::CIdentifiableContractEventInfo; }
	if (typeId == "ContractType"){ return new imtauth::CIdentifiableContractTypeInfo; }
	if (typeId == "ContractPartyPrivateInfo"){ return new imtauth::CIdentifiableContractPartyPrivateInfo; }
	if (typeId == "ContractMemberAcceptance"){ return new imtauth::CIdentifiableContractMemberAcceptance; }
	if (typeId == "ProductPermissionSnapshot"){ return new imtauth::CIdentifiableProductPermissionSnapshot; }
	if (typeId == "TenantMembership"){
		return new imtauth::CIdentifiableTenantMembership;
	}
	if (typeId == "Tenant"){
		return new imtauth::CIdentifiableTenantInfo;
	}
	if (typeId == "TenantInvitation"){
		return new imtauth::CIdentifiableTenantInvitation;
	}
	if (typeId == "DocumentShare"){
		return new imtauth::CIdentifiableDocumentShareInfo;
	}
	if (typeId == "PersonalAccessToken"){
		return new imtauth::CPersonalAccessToken;
	}
	if (typeId == "User"){
		return new imtauth::CIdentifiableUserInfo;
	}
	if (typeId == "UserGroup"){
		return new imtauth::CIdentifiableUserGroupInfo;
	}
	if (typeId == "UserVerification"){
		return new imtauth::CIdentifiableUserVerificationInfo;
	}
	if (typeId == "Role"){
		return new imtauth::CRole;
	}
	if (typeId == "PartyRole"){
		return new imtauth::CIdentifiablePartyRoleInfo;
	}

	return nullptr;
}


// private methods

bool CTestCollectionComp::IsSelected(const QByteArray& objectId, const iprm::IParamsSet& selectionParams) const
{
	DataPtr dataPtr;
	if (!BaseClass2::GetObjectData(objectId, dataPtr) || !dataPtr.IsValid()){
		return false;
	}

	iprm::TParamsPtr<iprm::ITextParam> productPtr(&selectionParams, "ProductId", false);
	if (productPtr.IsValid() && !productPtr->GetText().isEmpty()){
		QString value;
		if (!GetFieldValue(*dataPtr, "ProductId", value) || value != productPtr->GetText()){ return false; }
	}
	iprm::TParamsPtr<iprm::ITextParam> partyPtr(&selectionParams, "PartyTenantId", false);
	if (partyPtr.IsValid()){
		const imtauth::IContractInfo* contractPtr = dynamic_cast<const imtauth::IContractInfo*>(dataPtr.GetPtr());
		bool isParty = false;
		if (contractPtr != nullptr){
			for (const auto& party : contractPtr->GetParties()){ isParty = isParty || party.tenantId == partyPtr->GetText().toUtf8(); }
		}
		if (!isParty){ return false; }
	}

	iprm::TParamsPtr<iprm::ITextParam> frameworksPtr(&selectionParams, "FrameworkIds", false);
	if (frameworksPtr.IsValid()){
		const imtauth::IContractInfo* contractPtr = dynamic_cast<const imtauth::IContractInfo*>(dataPtr.GetPtr());
		if (contractPtr == nullptr || !frameworksPtr->GetText().split(',').contains(QString::fromUtf8(imtauth::GetFrameworkId(*contractPtr)))){
			return false;
		}
	}

	iprm::TParamsPtr<iprm::IIdParam> parentTenantIdParamPtr(&selectionParams, "ParentTenantId", false);
	if (parentTenantIdParamPtr.IsValid()){
		QString value;
		if (!GetFieldValue(*dataPtr, "ParentTenantId", value) || value != QString::fromUtf8(parentTenantIdParamPtr->GetId())){
			return false;
		}
	}

	iprm::TParamsPtr<imtbase::IComplexCollectionFilter> complexFilterPtr(&selectionParams, "ComplexFilter", false);

	return !complexFilterPtr.IsValid() || Matches(*dataPtr, complexFilterPtr->GetFilterExpression());
}


bool CTestCollectionComp::Matches(const istd::IChangeable& object, const imtbase::IComplexCollectionFilter::FilterExpression& expression) const
{
	if (expression.fieldFilters.isEmpty() && expression.filterExpressions.isEmpty()){
		return true;
	}

	QList<bool> results;
	for (const imtbase::IComplexCollectionFilter::FieldFilter& fieldFilter : expression.fieldFilters){
		QString value;
		const bool isKnown = GetFieldValue(object, fieldFilter.fieldId, value);
		if (!isKnown){
			QMutexLocker locker(&m_recordMutex);
			m_unknownFieldIds.insert(fieldFilter.fieldId);
		}

		const QString filterValue = fieldFilter.filterValue.toString();
		bool isMatch = false;
		if (isKnown && fieldFilter.filterOperation == imtbase::IComplexCollectionFilter::FO_EQUAL){
			isMatch = value == filterValue;
		}
		else if (isKnown && fieldFilter.filterOperation == imtbase::IComplexCollectionFilter::FO_CONTAINS){
			isMatch = value.contains(filterValue, Qt::CaseInsensitive);
		}

		results.append(isMatch);
	}

	for (const imtbase::IComplexCollectionFilter::FilterExpression& nested : expression.filterExpressions){
		results.append(Matches(object, nested));
	}

	if (expression.logicalOperation == imtbase::IComplexCollectionFilter::LO_OR){
		return results.contains(true);
	}

	return !results.contains(false);
}


bool CTestCollectionComp::IsUnique(const istd::IChangeable& object, const QByteArray& objectId) const
{
	const QString key = m_uniqueKeyGetter ? m_uniqueKeyGetter(object) : QString();
	if (key.isEmpty()){
		return true;
	}

	for (const QByteArray& otherId : BaseClass2::GetElementIds()){
		imtbase::IObjectCollection::DataPtr otherPtr;
		if (otherId != objectId && BaseClass2::GetObjectData(otherId, otherPtr) && m_uniqueKeyGetter(*otherPtr) == key){
			return false;
		}
	}

	return true;
}


bool CTestCollectionComp::HasInvalidUuid(const imtbase::IComplexCollectionFilter::FilterExpression& expression) const
{
	for (const imtbase::IComplexCollectionFilter::FieldFilter& fieldFilter : expression.fieldFilters){
		if (m_uuidFieldIds.contains(fieldFilter.fieldId) && !imtbase::isValidUuid(fieldFilter.filterValue.toString().toUtf8())){
			return true;
		}
	}

	for (const imtbase::IComplexCollectionFilter::FilterExpression& nested : expression.filterExpressions){
		if (HasInvalidUuid(nested)){
			return true;
		}
	}

	return false;
}


bool CTestCollectionComp::GetFieldValue(const istd::IChangeable& object, const QByteArray& fieldId, QString& value) const
{
	QByteArray rawValue;
	bool isKnown = false;

	if (const imtauth::IContractInfo* contractPtr = dynamic_cast<const imtauth::IContractInfo*>(&object)){
		isKnown = fieldId == "ProductId";
		rawValue = contractPtr->GetProductId();
	}
	else if (const imtauth::CProductPermissionSnapshot* snapshotPtr = dynamic_cast<const imtauth::CProductPermissionSnapshot*>(&object)){
		isKnown = fieldId == "ProductId";
		rawValue = snapshotPtr->GetProductId();
	}
	else if (const imtauth::ITenantMembership* membershipPtr = dynamic_cast<const imtauth::ITenantMembership*>(&object)){
		isKnown = fieldId == "UserId" || fieldId == "TenantId";
		rawValue = fieldId == "UserId" ? membershipPtr->GetUserId() : membershipPtr->GetTenantId();
	}
	else if (const imtauth::ITenantInfo* tenantPtr = dynamic_cast<const imtauth::ITenantInfo*>(&object)){
		if (fieldId == "Name"){
			value = tenantPtr->GetTenantName();
			return true;
		}
		isKnown = fieldId == "OwnerId" || fieldId == "CreatorId" || fieldId == "CreatorTenantId" || fieldId == "ParentTenantId" || fieldId == "Id";
		rawValue = fieldId == "OwnerId" ? tenantPtr->GetOwnerId()
					: fieldId == "CreatorId" ? tenantPtr->GetCreatorId()
					: fieldId == "CreatorTenantId" ? tenantPtr->GetCreatorTenantId()
					: fieldId == "ParentTenantId" ? tenantPtr->GetParentTenantId()
					: tenantPtr->GetTenantId();
	}
	else if (const imtauth::ITenantInvitation* invitationPtr = dynamic_cast<const imtauth::ITenantInvitation*>(&object)){
		isKnown = fieldId == "UserId" || fieldId == "TenantId" || fieldId == "InvitedByUserId" || fieldId == "RevokedByUserId";
		rawValue = fieldId == "UserId" ? invitationPtr->GetUserId()
					: fieldId == "TenantId" ? invitationPtr->GetTenantId()
					: fieldId == "InvitedByUserId" ? invitationPtr->GetInvitedByUserId()
					: invitationPtr->GetRevokedByUserId();
	}
	else if (const imtauth::IDocumentShareInfo* sharePtr = dynamic_cast<const imtauth::IDocumentShareInfo*>(&object)){
		isKnown = fieldId == "EntityId" || fieldId == "OwnerTenantId" || fieldId == "TargetTenantId";
		rawValue = fieldId == "EntityId" ? sharePtr->GetEntityId()
					: fieldId == "OwnerTenantId" ? sharePtr->GetOwnerTenantId()
					: sharePtr->GetTargetTenantId();
	}
	else if (const imtauth::IPartyRoleInfo* partyRolePtr = dynamic_cast<const imtauth::IPartyRoleInfo*>(&object)){
		isKnown = fieldId == "OwnerTenantId";
		rawValue = partyRolePtr->GetOwnerTenantId();
	}
	else if (const imtauth::IContractTypeInfo* contractTypePtr = dynamic_cast<const imtauth::IContractTypeInfo*>(&object)){
		isKnown = fieldId == "OwnerTenantId";
		rawValue = contractTypePtr->GetOwnerTenantId();
	}
	// The columns of the journal as CContractEventDbDelegateComp writes them
	else if (const imtauth::IContractEventInfo* eventPtr = dynamic_cast<const imtauth::IContractEventInfo*>(&object)){
		isKnown = fieldId == "ContractId" || fieldId == "TenantId";
		rawValue = fieldId == "ContractId" ? eventPtr->GetContractId() : eventPtr->GetTenantId();
	}
	else if (const imtauth::IContractMemberAcceptance* acceptancePtr = dynamic_cast<const imtauth::IContractMemberAcceptance*>(&object)){
		isKnown = fieldId == "ContractId" || fieldId == "UserId";
		rawValue = fieldId == "ContractId" ? acceptancePtr->GetContractId() : acceptancePtr->GetUserId();
	}
	else if (const imtauth::IPersonalAccessToken* tokenPtr = dynamic_cast<const imtauth::IPersonalAccessToken*>(&object)){
		isKnown = fieldId == "UserId" || fieldId == "TokenHash";
		rawValue = fieldId == "UserId" ? tokenPtr->GetUserId() : tokenPtr->GetTokenHash();
	}

	if (isKnown){
		value = QString::fromUtf8(rawValue);
	}

	return isKnown;
}


// public methods of CTestRelationshipProviderComp

void CTestRelationshipProviderComp::AddRelationship(
			const QByteArray& tenantId,
			const QByteArray& otherTenantId,
			const QDateTime& relatedSince,
			bool isEffective,
			const QByteArray& contractId)
{
	m_relationships.append({tenantId, otherTenantId, relatedSince, isEffective, contractId.isEmpty() ? ContractOf(tenantId, otherTenantId) : contractId});
}


void CTestRelationshipProviderComp::SetDistribution(const QByteArray& tenantId, const QByteArray& contractId, int distributionMode, const QByteArrayList& groupIds)
{
	const QByteArray key = tenantId + '/' + contractId;
	if (distributionMode < 0){
		m_distributions.remove(key);

		return;
	}

	imtauth::ContractShareDistribution distribution;
	distribution.contractId = contractId;
	distribution.distributionMode = distributionMode;
	distribution.groupIds = groupIds;
	m_distributions.insert(key, distribution);
}


QByteArray CTestRelationshipProviderComp::ContractOf(const QByteArray& tenantId, const QByteArray& otherTenantId)
{
	return QByteArrayLiteral("contract-") + tenantId + otherTenantId;
}


void CTestRelationshipProviderComp::SetReadable(bool isReadable)
{
	m_isReadable = isReadable;
}


void CTestRelationshipProviderComp::SetPartialRead(bool isPartial)
{
	m_isPartialRead = isPartial;
}


void CTestRelationshipProviderComp::SetNamesHidden(bool areHidden)
{
	m_areNamesHidden = areHidden;
}


void CTestRelationshipProviderComp::SetAudienceContract(const QByteArray& tenantId, const QByteArray& contractId, bool isInForce)
{
	AudienceContract& contract = m_audienceContracts[contractId];
	contract.tenantId = tenantId;
	contract.isInForce = isInForce;
}


void CTestRelationshipProviderComp::SetBoundUser(const QByteArray& contractId, const QByteArray& userId, bool isBound)
{
	AudienceContract& contract = m_audienceContracts[contractId];
	if (isBound){
		contract.boundUserIds.insert(userId);
	}
	else{
		contract.boundUserIds.remove(userId);
	}

	++contract.revision;
}


int CTestRelationshipProviderComp::GetBoundAudienceReadCount() const
{
	return m_boundAudienceReadCount;
}


int CTestRelationshipProviderComp::GetReadCount() const
{
	return m_readCount;
}


// reimplemented (imtauth::ITenantRelationshipProvider)

imtauth::RelatedTenantInfos CTestRelationshipProviderComp::GetRelatedTenants(const QByteArray& tenantId, const QByteArray& productId, QString* /*tenantNamePtr*/, bool* isReadPtr) const
{
	++m_readCount;
	const bool isOfProduct = productId == s_productId;
	if (isReadPtr != nullptr){
		*isReadPtr = isOfProduct && m_isReadable && !m_isPartialRead;
	}

	imtauth::RelatedTenantInfos retVal;
	if (!isOfProduct || !m_isReadable){
		return retVal;
	}

	for (const Relationship& relationship : m_relationships){
		QByteArray partnerId;
		if (relationship.tenantId == tenantId){
			partnerId = relationship.otherTenantId;
		}
		else if (relationship.otherTenantId == tenantId){
			partnerId = relationship.tenantId;
		}
		else{
			continue;
		}

		int partnerIndex = -1;
		for (int i = 0; i < retVal.size(); ++i){
			if (retVal[i].tenantId == partnerId){
				partnerIndex = i;
				break;
			}
		}

		if (partnerIndex < 0){
			imtauth::RelatedTenantInfo relatedTenant;
			relatedTenant.tenantId = partnerId;
			relatedTenant.tenantName = m_areNamesHidden ? QString() : QString::fromUtf8(partnerId);
			relatedTenant.isKnown = !m_areNamesHidden;
			relatedTenant.relatedSince = relationship.relatedSince;
			relatedTenant.isEffective = false;
			retVal.append(relatedTenant);
			partnerIndex = int(retVal.size()) - 1;
		}

		// The contract of the two, whose link allows to share while it is in force
		imtauth::RelatedTenantInfo& relatedTenant = retVal[partnerIndex];
		relatedTenant.relatedContractIds.append(relationship.contractId);
		if (relationship.isEffective){
			relatedTenant.isEffective = true;
			relatedTenant.sharingContractIds.append(relationship.contractId);

			// Only the decisions of the asking tenant
			const auto distributionIter = m_distributions.constFind(tenantId + '/' + relationship.contractId);
			if (distributionIter != m_distributions.constEnd()){
				relatedTenant.sharingDistributions.append(*distributionIter);
			}
		}
	}

	return retVal;
}


imtauth::AudienceSharingContracts CTestRelationshipProviderComp::GetAudienceSharingContracts(const QByteArray& tenantId, const QByteArray& productId, bool* isReadPtr) const
{
	const bool isOfProduct = productId == s_productId;
	if (isReadPtr != nullptr){
		*isReadPtr = isOfProduct && m_isReadable;
	}

	imtauth::AudienceSharingContracts retVal;
	if (!isOfProduct || !m_isReadable){
		return retVal;
	}

	for (auto iter = m_audienceContracts.constBegin(); iter != m_audienceContracts.constEnd(); ++iter){
		if (iter->tenantId != tenantId || !iter->isInForce){
			continue;
		}

		imtauth::AudienceSharingContract contract;
		contract.title.contractId = iter.key();
		contract.title.name = QStringLiteral("People ") + QString::fromUtf8(iter.key());
		contract.audienceRevision = iter->revision;
		const auto distributionIter = m_distributions.constFind(tenantId + '/' + iter.key());
		if (distributionIter != m_distributions.constEnd()){
			contract.distribution = *distributionIter;
		}

		retVal.append(contract);
	}

	return retVal;
}


imtauth::RelatedTenantInfos CTestRelationshipProviderComp::GetPersonalShareTargets(
			const QByteArray& userId,
			const QByteArray& productId,
			const QByteArray& contractId,
			bool* isReadPtr) const
{
	const bool isOfProduct = productId == s_productId;
	if (isReadPtr != nullptr){
		*isReadPtr = isOfProduct && m_isReadable;
	}

	imtauth::RelatedTenantInfos retVal;
	if (!isOfProduct || !m_isReadable){
		return retVal;
	}

	for (auto iter = m_audienceContracts.constBegin(); iter != m_audienceContracts.constEnd(); ++iter){
		if (!iter->isInForce || !iter->boundUserIds.contains(userId) || (!contractId.isEmpty() && iter.key() != contractId)){
			continue;
		}

		int targetIndex = -1;
		for (int i = 0; i < retVal.size(); ++i){
			if (retVal[i].tenantId == iter->tenantId){
				targetIndex = i;
			}
		}

		if (targetIndex < 0){
			imtauth::RelatedTenantInfo target;
			target.tenantId = iter->tenantId;
			target.tenantName = QStringLiteral("Organization ") + QString::fromUtf8(iter->tenantId);
			retVal.append(target);
			targetIndex = int(retVal.size()) - 1;
		}

		imtauth::ContractTitle title;
		title.contractId = iter.key();
		title.name = QStringLiteral("People ") + QString::fromUtf8(iter.key());
		retVal[targetIndex].relatedContractIds.append(iter.key());
		retVal[targetIndex].sharingContractIds.append(iter.key());
		retVal[targetIndex].sharingContracts.append(title);
	}

	return retVal;
}


bool CTestRelationshipProviderComp::FilterBoundAudience(
			const QByteArray& tenantId,
			const QByteArray& productId,
			const QByteArray& contractId,
			const QByteArrayList& userIds,
			QByteArrayList& boundUserIds) const
{
	++m_boundAudienceReadCount;
	const QByteArrayList askedIds = userIds;
	boundUserIds.clear();
	if (productId != s_productId || !m_isReadable){
		return false;
	}

	const auto iter = m_audienceContracts.constFind(contractId);
	if (iter == m_audienceContracts.constEnd() || iter->tenantId != tenantId || !iter->isInForce){
		return true;
	}

	for (const QByteArray& userId : askedIds){
		if (iter->boundUserIds.contains(userId)){
			boundUserIds.append(userId);
		}
	}

	return true;
}


