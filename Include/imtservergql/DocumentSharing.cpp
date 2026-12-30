// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtservergql/DocumentSharing.h>


// ACF includes
#include <ilog/CMessageContainer.h>
#include <iprm/CParamsSet.h>
#include <istd/TDelPtr.h>

// ImtCore includes
#include <imtauth/CContractDocumentFilter.h>
#include <imtauth/CUserInfo.h>
#include <imtauth/CTenantFilterParam.h>
#include <imtbase/COperationContext.h>
#include <imtbase/imtbase.h>
#include <imtcol/CDocumentCollectionFilter.h>
#include <imtcol/CObjectIdFilter.h>
#include <imtauthgql/imtauthgql.h>
#include <imtgql/imtgql.h>
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/ImtCollection.h>


namespace imtservergql
{


QString DocumentAccessLevelToString(imtauth::IDocumentShareInfo::AccessLevel accessLevel)
{
	switch (accessLevel){
	case imtauth::IDocumentShareInfo::DAL_VIEW:
		return QStringLiteral("View");
	case imtauth::IDocumentShareInfo::DAL_EDIT:
		return QStringLiteral("Edit");
	case imtauth::IDocumentShareInfo::DAL_OWNER:
		return QStringLiteral("Owner");
	case imtauth::IDocumentShareInfo::DAL_NONE:
		break;
	}

	return QStringLiteral("None");
}


imtauth::IDocumentShareInfo::AccessLevel DocumentAccessLevelFromString(const QString& accessLevel)
{
	if (accessLevel == QStringLiteral("View")){
		return imtauth::IDocumentShareInfo::DAL_VIEW;
	}

	if (accessLevel == QStringLiteral("Edit")){
		return imtauth::IDocumentShareInfo::DAL_EDIT;
	}

	return imtauth::IDocumentShareInfo::DAL_NONE;
}


QString DocumentShareStatusToString(imtauth::IDocumentShareInfo::ShareStatus status)
{
	switch (status){
	case imtauth::IDocumentShareInfo::DSS_ACTIVE:
		return QStringLiteral("Active");
	case imtauth::IDocumentShareInfo::DSS_DECLINED:
		return QStringLiteral("Declined");
	case imtauth::IDocumentShareInfo::DSS_SUSPENDED:
		return QStringLiteral("Suspended");
	case imtauth::IDocumentShareInfo::DSS_PENDING:
		break;
	}

	return QStringLiteral("Pending");
}


QString DocumentDistributionModeToString(imtauth::IDocumentShareInfo::DistributionMode mode)
{
	return imtauth::DistributionModeToString(mode);
}


bool DocumentDistributionModeFromString(const QString& name, imtauth::IDocumentShareInfo::DistributionMode& mode)
{
	const int modeValue = imtauth::DistributionModeFromString(name);
	if (modeValue < 0){
		return false;
	}

	mode = static_cast<imtauth::IDocumentShareInfo::DistributionMode>(modeValue);

	return true;
}


imtauth::IContractDocumentFilterUniquePtr CreateContractDocumentFilter(const QString& mode, const QByteArrayList& contractIds)
{
	if (mode.isEmpty() && contractIds.isEmpty()){
		return nullptr;
	}

	imtauth::IContractDocumentFilterUniquePtr retVal(new imtauth::CContractDocumentFilter());
	if (mode == QStringLiteral("WithContract")){
		retVal->SetFilterMode(imtauth::IContractDocumentFilter::FM_WITH_CONTRACT);
	}
	else if (mode == QStringLiteral("WithoutContract")){
		retVal->SetFilterMode(imtauth::IContractDocumentFilter::FM_WITHOUT_CONTRACT);
	}
	else{
		QByteArrayList uniqueIds;
		for (const QByteArray& contractId : contractIds){
			if (!contractId.isEmpty() && !uniqueIds.contains(contractId)){
				uniqueIds.append(contractId);
			}
		}

		retVal->SetFilterMode(imtauth::IContractDocumentFilter::FM_ANY);
		retVal->SetContractIds(uniqueIds);
	}

	return retVal;
}


imtauth::IContractDocumentFilterUniquePtr CreateContractDocumentFilter(const QByteArray& headerValue)
{
	const QByteArray value = headerValue.trimmed();
	if (value.isEmpty()){
		return nullptr;
	}

	if (value == "WithContract" || value == "WithoutContract"){
		return CreateContractDocumentFilter(QString::fromUtf8(value), QByteArrayList());
	}

	QByteArrayList contractIds;
	for (const QByteArray& contractId : value.split(',')){
		contractIds.append(contractId.trimmed());
	}

	return CreateContractDocumentFilter(QStringLiteral("Any"), contractIds);
}


imtauth::SharingScope SharingScopeFromString(const QString& sharingScope)
{
	if (sharingScope == QStringLiteral("Own")){
		return imtauth::SS_OWN;
	}

	if (sharingScope == QStringLiteral("Incoming")){
		return imtauth::SS_INCOMING;
	}

	if (sharingScope == QStringLiteral("Outgoing")){
		return imtauth::SS_OUTGOING;
	}

	return imtauth::SS_ALL;
}


sdl::V1_0::imtbase::CDocumentShare CreateDocumentShareRepresentation(
			const imtauth::IDocumentShareInfo& shareInfo,
			const imtauth::IDocumentShareManager* shareManagerPtr,
			const QByteArray& tenantId,
			imtbase::TenantType tenantType)
{
	sdl::V1_0::imtbase::CDocumentShare retVal;
	retVal.id = shareInfo.GetShareId();
	retVal.collectionId = shareInfo.GetCollectionId();
	retVal.objectId = shareInfo.GetEntityId();
	retVal.objectName = shareInfo.GetEntityName();
	retVal.ownerTenantId = shareInfo.GetOwnerTenantId();
	retVal.ownerTenantName = shareInfo.GetOwnerTenantName();
	retVal.targetTenantId = shareInfo.GetTargetTenantId();
	retVal.targetTenantName = shareInfo.GetTargetTenantName();
	retVal.targetGroupIds.Emplace();

	// Who of the target organization sees the document is its own business
	if (shareInfo.GetTargetTenantId() == tenantId){
		retVal.targetGroupIds->FromList(shareInfo.GetTargetGroupIds());
		retVal.distributionMode = DocumentDistributionModeToString(shareInfo.GetDistributionMode());
	}

	retVal.contractId = shareInfo.GetContractId();
	retVal.accessLevel = DocumentAccessLevelToString(shareInfo.GetAccessLevel());
	retVal.status = DocumentShareStatusToString(shareInfo.GetStatus());
	retVal.isEffective = shareManagerPtr != nullptr && shareManagerPtr->IsShareEffective(shareInfo, tenantId, tenantType);
	retVal.validUntil = shareInfo.GetValidUntil().toString(Qt::ISODateWithMs);
	retVal.message = shareInfo.GetMessage();
	retVal.createdAt = shareInfo.GetCreatedAt().toString(Qt::ISODateWithMs);
	retVal.updatedAt = shareInfo.GetUpdatedAt().toString(Qt::ISODateWithMs);

	return retVal;
}


bool IsAccessCheckBypassed(const imtgql::CGqlRequest& gqlRequest)
{
	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();

	return imtauthgql::IsSuperuserRequest(gqlRequest) && gqlContextPtr != nullptr && gqlContextPtr->GetTenantId().isEmpty();
}


QByteArray GetShareOwnerId(const imtgql::CGqlRequest& gqlRequest, imtbase::TenantType& tenantType)
{
	tenantType = imtbase::TT_ORGANIZATION;

	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	if (gqlContextPtr == nullptr){
		return QByteArray();
	}

	const QByteArray retVal = imtgql::GetDataTenantId(*gqlContextPtr, tenantType);
	if (tenantType == imtbase::TT_USER && imtauthgql::IsSuperuserRequest(gqlRequest)){
		return QByteArray();
	}

	return retVal;
}


namespace
{


/**
	The parameters that select the objects of the sharing scope among the given ones.
*/
bool SetSharingScopeParams(
			iprm::CParamsSet& filterParams,
			const imtauth::ITenantFilterParam& tenantFilter,
			const QByteArrayList& objectIds,
			imtauth::SharingScope sharingScope,
			imtauth::IDocumentShareInfo::AccessLevel accessLevel)
{
	istd::TDelPtr<imtauth::CTenantFilterParam> tenantFilterPtr(new imtauth::CTenantFilterParam);
	if (!tenantFilterPtr->CopyFrom(tenantFilter)){
		return false;
	}

	tenantFilterPtr->SetSharingScope(sharingScope);
	tenantFilterPtr->SetMinimumAccessLevel(accessLevel);

	istd::TDelPtr<imtcol::CObjectIdFilter> objectIdFilterPtr(new imtcol::CObjectIdFilter);
	objectIdFilterPtr->SetObjectIds(objectIds);
	objectIdFilterPtr->SetConditionType(imtcol::IObjectIdFilter::CT_IN);

	filterParams.SetEditableParameter("TenantFilter", tenantFilterPtr.PopPtr(), true);
	filterParams.SetEditableParameter(imtcol::IObjectIdFilter::PARAM_ID, objectIdFilterPtr.PopPtr(), true);

	return true;
}


QByteArrayList GetFilledUniqueIds(const QByteArrayList& objectIds)
{
	QByteArrayList retVal = imtbase::UniqueIds(objectIds);
	retVal.removeAll(QByteArray());

	return retVal;
}


} // namespace


QSet<QByteArray> SelectObjectsInSharingScope(
			const imtbase::IObjectCollection& collection,
			const imtauth::ITenantFilterParam& tenantFilter,
			const QByteArrayList& objectIds,
			imtauth::SharingScope sharingScope,
			imtauth::IDocumentShareInfo::AccessLevel accessLevel,
			bool* isReadPtr)
{
	const QByteArrayList uniqueIds = GetFilledUniqueIds(objectIds);
	if (uniqueIds.isEmpty()){
		return QSet<QByteArray>();
	}

	iprm::CParamsSet filterParams;
	ilog::CMessageContainer readErrors;
	QByteArrayList selectedIds;
	const bool isFilterSet = SetSharingScopeParams(filterParams, tenantFilter, uniqueIds, sharingScope, accessLevel);
	if (isFilterSet){
		selectedIds = collection.GetElementIds(0, -1, &filterParams, &readErrors);
	}

	if (isReadPtr != nullptr && (!isFilterSet || readErrors.GetWorstCategory() >= istd::IInformationProvider::IC_ERROR)){
		*isReadPtr = false;
	}

	return QSet<QByteArray>(uniqueIds.cbegin(), uniqueIds.cend()) & QSet<QByteArray>(selectedIds.cbegin(), selectedIds.cend());
}


bool AreObjectsInSharingScope(
			const imtbase::IObjectCollection& collection,
			const imtauth::ITenantFilterParam& tenantFilter,
			const QByteArrayList& objectIds,
			imtauth::SharingScope sharingScope,
			imtauth::IDocumentShareInfo::AccessLevel accessLevel)
{
	const QByteArrayList uniqueIds = GetFilledUniqueIds(objectIds);
	if (uniqueIds.isEmpty()){
		return true;
	}

	iprm::CParamsSet filterParams;
	if (!SetSharingScopeParams(filterParams, tenantFilter, uniqueIds, sharingScope, accessLevel)){
		return false;
	}

	// The count is never cached, so a revoked share takes effect immediately
	return collection.GetElementsCount(&filterParams) == uniqueIds.size();
}


bool SelectSystemDocuments(
			const imtbase::IObjectCollection& collection,
			const QByteArrayList& objectIds,
			QByteArrayList& systemObjectIds)
{
	systemObjectIds.clear();

	if (objectIds.isEmpty()){
		return true;
	}

	imtauth::CTenantFilterParam tenantFilter;
	tenantFilter.SetTenantId(imtbase::s_systemTenantId.toByteArray());
	tenantFilter.SetTenantType(imtbase::TT_SYSTEM);

	imtcol::CObjectIdFilter objectIdFilter;
	objectIdFilter.SetObjectIds(objectIds);

	imtcol::CDocumentCollectionFilter documentFilter;
	documentFilter.AddDocumentState(imtcol::IDocumentCollectionFilter::DS_ACTIVE);
	documentFilter.AddDocumentState(imtcol::IDocumentCollectionFilter::DS_DISABLED);

	iprm::CParamsSet filterParams;
	filterParams.SetEditableParameter(QByteArrayLiteral("TenantFilter"), &tenantFilter);
	filterParams.SetEditableParameter(imtcol::IObjectIdFilter::PARAM_ID, &objectIdFilter);
	filterParams.SetEditableParameter(QByteArrayLiteral("DocumentFilter"), &documentFilter);

	ilog::CMessageContainer selectionLog;
	const imtbase::ICollectionInfo::Ids selectedIds = collection.GetElementIds(0, -1, &filterParams, &selectionLog);
	if (selectionLog.GetWorstCategory() >= istd::IInformationProvider::IC_ERROR){
		return false;
	}

	if (selectedIds.isEmpty()){
		return true;
	}

	// A collection that does not know the tenant filter selects the objects with and without the system documents alike
	tenantFilter.SetFilterMode(imtauth::TFM_EXCLUDE);

	const imtbase::ICollectionInfo::Ids otherIds = collection.GetElementIds(0, -1, &filterParams, &selectionLog);
	if (selectionLog.GetWorstCategory() >= istd::IInformationProvider::IC_ERROR){
		return false;
	}

	for (const QByteArray& objectId : objectIds){
		if (selectedIds.contains(objectId) && !otherIds.contains(objectId) && !systemObjectIds.contains(objectId)){
			systemObjectIds.append(objectId);
		}
	}

	return true;
}


void SetEffectiveShares(imtauth::ITenantFilterParam& tenantFilter, const imtauth::IDocumentShareManager* shareManagerPtr)
{
	if (tenantFilter.GetTenantType() != imtbase::TT_ORGANIZATION || tenantFilter.GetTenantId().isEmpty()){
		return;
	}

	const QByteArrayList shareKeys = shareManagerPtr != nullptr ? shareManagerPtr->GetEffectiveShareKeys(tenantFilter.GetTenantId()) : QByteArrayList();
	tenantFilter.SetEffectiveShareKeys(shareKeys, true);

	// The groups of the user and IsShareDistributor of the filter decide which contracts let the user see their shares
	tenantFilter.SetDefaultDistributedShareKeys(shareManagerPtr != nullptr ? shareManagerPtr->GetDefaultDistributedShareKeys(tenantFilter) : QByteArrayList());
	if (shareManagerPtr != nullptr){
		tenantFilter.SetSharesRevision(shareManagerPtr->GetSharesRevision());
	}
}


void RecordShareEvents(
			imtauth::IContractDocumentJournal* journalPtr,
			const imtgql::CGqlRequest& gqlRequest,
			imtauth::IContractEventInfo::EventType eventType,
			const imtauth::DocumentShares& shares,
			bool isByTarget)
{
	const imtgql::IGqlContext* contextPtr = gqlRequest.GetRequestContext();
	if (journalPtr == nullptr || contextPtr == nullptr || shares.isEmpty()){
		return;
	}

	const imtauth::IUserInfo* userInfoPtr = contextPtr->GetUserInfo();
	const QString userName = userInfoPtr != nullptr ? userInfoPtr->GetName() : QString();

	// The shares of a contract between the same two organizations are one event
	QList<QByteArray> keys;
	QHash<QByteArray, imtauth::ContractDocumentEvent> events;
	QHash<QByteArray, QStringList> names;
	for (const imtauth::IDocumentShareInfoSharedPtr& sharePtr : shares){
		if (!sharePtr.IsValid() || sharePtr->GetContractId().isEmpty()){
			continue;
		}

		const QByteArray actorTenantId = isByTarget ? sharePtr->GetTargetTenantId() : sharePtr->GetOwnerTenantId();
		const QByteArray peerTenantId = isByTarget ? sharePtr->GetOwnerTenantId() : sharePtr->GetTargetTenantId();
		const QByteArray key = sharePtr->GetContractId() + '/' + actorTenantId + '/' + peerTenantId;
		if (!events.contains(key)){
			imtauth::ContractDocumentEvent event;
			event.contractId = sharePtr->GetContractId();
			event.eventType = eventType;
			event.tenantId = actorTenantId;
			event.peerTenantId = peerTenantId;
			event.userId = contextPtr->GetUserId();
			event.userName = userName;
			events.insert(key, event);
			keys.append(key);
		}

		const QString name = sharePtr->GetEntityName().isEmpty() ? QString::fromUtf8(sharePtr->GetEntityId()) : sharePtr->GetEntityName();
		if (!names[key].contains(name)){
			names[key].append(name);
		}
	}

	static const int s_maxNamesCount = 5;

	imtauth::ContractDocumentEvents retVal;
	for (const QByteArray& key : std::as_const(keys)){
		imtauth::ContractDocumentEvent event = events.value(key);
		const QStringList eventNames = names.value(key);
		event.comment = eventNames.mid(0, s_maxNamesCount).join(QStringLiteral(", "));
		if (eventNames.size() > s_maxNamesCount){
			event.comment += QStringLiteral(" +%1").arg(eventNames.size() - s_maxNamesCount);
		}

		retVal.append(event);
	}

	journalPtr->RecordDocumentEvents(contextPtr->GetProductId(), retVal);
}


bool HasObjectAccess(
			const imtbase::IObjectCollection& collection,
			const imtauth::IDocumentShareManager* shareManagerPtr,
			const imtgql::CGqlRequest& gqlRequest,
			const QByteArrayList& objectIds,
			imtauth::IDocumentShareInfo::AccessLevel accessLevel)
{
	if (IsAccessCheckBypassed(gqlRequest)){
		return true;
	}

	istd::TDelPtr<imtauth::CTenantFilterParam> tenantFilterPtr(imtauthgql::CreateTenantFilterParam(gqlRequest));
	if (!tenantFilterPtr.IsValid()){
		return false;
	}

	SetEffectiveShares(*tenantFilterPtr, shareManagerPtr);

	return AreObjectsInSharingScope(collection, *tenantFilterPtr, objectIds, imtauth::SS_ACCESSIBLE, accessLevel);
}


imtbase::IOperationContext* CreateRequestOperationContext(const imtgql::CGqlRequest& gqlRequest)
{
	const imtgql::IGqlContext* requestContextPtr = gqlRequest.GetRequestContext();
	if (requestContextPtr == nullptr){
		return nullptr;
	}

	istd::TDelPtr<imtbase::COperationContext> operationContextPtr(new imtbase::COperationContext);

	const imtauth::CIdentifiableUserInfo* userInfoPtr = dynamic_cast<const imtauth::CIdentifiableUserInfo*>(requestContextPtr->GetUserInfo());
	if (userInfoPtr != nullptr){
		imtbase::IOperationContext::IdentifableObjectInfo objectInfo;
		objectInfo.id = userInfoPtr->GetObjectUuid();
		objectInfo.name = userInfoPtr->GetName();
		operationContextPtr->SetOperationOwnerId(objectInfo);
	}

	imtbase::TenantType tenantType = imtbase::TT_ORGANIZATION;
	const QByteArray tenantId = imtgql::GetDataTenantId(*requestContextPtr, tenantType);
	operationContextPtr->SetTenantId(tenantId, tenantType);

	return operationContextPtr.PopPtr();
}


} // namespace imtservergql


