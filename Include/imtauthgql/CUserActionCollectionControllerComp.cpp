// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthgql/CUserActionCollectionControllerComp.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/UserActions.h>


// ACF includes
#include <iprm/CTextParam.h>

// ImtCore includes
#include <imtauth/IUserRecentAction.h>
#include <imtauth/CUserInfo.h>
#include <imtauth/CUserGroupFilter.h>
#include <imtcol/imtcol.h>
#include <imtgql/imtgql.h>
#include <imtservergql/imtservergql.h>


namespace imtauthgql
{


// protected methods

// reimplemented (sdl::V1_0::imtauth::CUserCollectionControllerCompBase)

bool CUserActionCollectionControllerComp::CreateRepresentationFromObject(
			const ::imtbase::IObjectCollectionIterator& objectCollectionIterator,
			const sdl::V1_0::imtauth::CGetUserActionsGqlRequest& getUserActionsRequest,
			sdl::V1_0::imtauth::CUserActionItemData& representationObject,
			QString& errorMessage) const
{
	if (!m_applicationInfoCompPtr.IsValid()){
		return false;
	}

	QByteArray objectId = objectCollectionIterator.GetObjectId();
	sdl::V1_0::imtauth::GetUserActionsRequestInfo requestInfo = getUserActionsRequest.GetRequestInfo();

	const imtauth::IUserRecentAction* userRecentActionPtr = nullptr;
	imtbase::IObjectCollection::DataPtr dataPtr;
	if (objectCollectionIterator.GetObjectData(dataPtr)){
		userRecentActionPtr = dynamic_cast<const imtauth::IUserRecentAction*>(dataPtr.GetPtr());
	}

	QString applicationId = m_applicationInfoCompPtr->GetApplicationAttribute(ibase::IApplicationInfo::AA_APPLICATION_ID);

	idoc::MetaInfoPtr metaInfoPtr = objectCollectionIterator.GetDataMetaInfo();
	if (!metaInfoPtr.IsValid()){
		return false;
	}

	if (userRecentActionPtr == nullptr){
		errorMessage = QStringLiteral("Unable to create representation from object '%1'").arg(objectId);
		SendErrorMessage(0, errorMessage, "CUserActionCollectionControllerComp");
		return false;
	}

	if (requestInfo.items.isIdRequested){
		representationObject.id = QByteArray(objectId);
	}

	if (requestInfo.items.isTypeIdRequested){
		representationObject.typeId = QByteArray(m_objectCollectionCompPtr->GetObjectTypeId(objectId));
	}

	QString scheme = "applink";
	QByteArray targetId = metaInfoPtr->GetMetaInfo(imtauth::IUserRecentAction::MIT_TARGET_ID).toString().toUtf8();
	QByteArray targetTypeId = metaInfoPtr->GetMetaInfo(imtauth::IUserRecentAction::MIT_TARGET_TYPE_ID).toString().toUtf8();
	QString targetTypeName = metaInfoPtr->GetMetaInfo(imtauth::IUserRecentAction::MIT_TARGET_TYPE_NAME).toString();
	// The name is stored in English. An empty language would translate into the language of the server.
	const imtgql::IGqlContext* gqlContextPtr = getUserActionsRequest.GetRequestContext();
	const QByteArray languageId = gqlContextPtr != nullptr ? gqlContextPtr->GetLanguageId() : QByteArray();
	if (!languageId.isEmpty()){
		targetTypeName = QString::fromUtf8(iqt::GetTranslation(m_translationManagerCompPtr.GetPtr(), targetTypeName.toUtf8(), languageId, "Attribute"));
	}

	QString targetSource = metaInfoPtr->GetMetaInfo(imtauth::IUserRecentAction::MIT_TARGET_SOURCE).toString();

	if (requestInfo.items.isTargetTypeLinkRequested){
		sdl::V1_0::imtbase::CObjectLink objectLink;
		objectLink.id = targetTypeId;
		objectLink.typeId = targetTypeId;
		objectLink.name = targetTypeName;

		sdl::V1_0::imtbase::CUrlParam urlParam;
		urlParam.scheme = scheme;
		urlParam.host = applicationId;
		urlParam.path = targetSource + "/" + targetTypeId;

		objectLink.url = urlParam;

		representationObject.targetTypeLink = objectLink;
	}

	if (requestInfo.items.isTargetLinkRequested){
		sdl::V1_0::imtbase::CObjectLink objectLink;
		objectLink.id = targetId;
		objectLink.name = metaInfoPtr->GetMetaInfo(imtauth::IUserRecentAction::MIT_TARGET_NAME).toString();
		objectLink.typeId = targetTypeId;

		sdl::V1_0::imtbase::CUrlParam urlParam;
		urlParam.scheme = scheme;
		urlParam.host = applicationId;

		urlParam.path = targetSource;
		if (!targetTypeId.isEmpty()){
			urlParam.path = *urlParam.path + QStringLiteral("/") + targetTypeId;
		}

		if (!targetId.isEmpty()){
			urlParam.path = *urlParam.path + QStringLiteral("/") + targetId;
		}

		objectLink.url = urlParam;

		representationObject.targetLink = objectLink;
	}

	if (requestInfo.items.isUserLinkRequested){
		sdl::V1_0::imtbase::CObjectLink objectLink;
		objectLink.id = metaInfoPtr->GetMetaInfo(imtauth::IUserRecentAction::MIT_USER_ID).toString().toUtf8();
		objectLink.typeId = QByteArrayLiteral("User");
		objectLink.name = metaInfoPtr->GetMetaInfo(imtauth::IUserRecentAction::MIT_USER_NAME).toString();

		sdl::V1_0::imtbase::CUrlParam urlParam;
		urlParam.scheme = "applink";
		urlParam.host = applicationId;
		urlParam.path = QByteArrayLiteral("Administration/Users/User/") + *objectLink.id;

		objectLink.url = urlParam;

		representationObject.userLink = objectLink;
	}

	if (requestInfo.items.isActionTypeRequested){
		imtauth::IUserRecentAction::ActionTypeInfo actionType = userRecentActionPtr->GetActionTypeInfo();
		representationObject.actionType = actionType.name;
	}

	if (requestInfo.items.isDescriptionRequested){
		imtauth::IUserRecentAction::ActionTypeInfo actionType = userRecentActionPtr->GetActionTypeInfo();
		representationObject.description = actionType.description;
	}

	if (requestInfo.items.isTimeStampRequested){
		representationObject.timeStamp = imtcol::CCollectionRepresentationConverter::ToIsoUtcText(userRecentActionPtr->GetTimestamp());
	}

	return true;
}


void CUserActionCollectionControllerComp::SetAdditionalFilters(
			const imtgql::CGqlRequest& gqlRequest,
			const imtgql::CGqlParamObject& /*viewParamsGql*/,
			iprm::CParamsSet* filterParamsPtr) const
{
	if (filterParamsPtr == nullptr){
		return;
	}

	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	auto* scopeParamPtr = new iprm::CTextParam();
	filterParamsPtr->SetEditableParameter("UserActionScope", scopeParamPtr, true);
	if (gqlContextPtr == nullptr || gqlContextPtr->GetPrincipalKind() != imtgql::IGqlContext::PK_USER){
		return;
	}

	const imtauth::IUserInfo* userInfoPtr = gqlContextPtr->GetUserInfo();
	if (userInfoPtr == nullptr){
		return;
	}

	imtbase::TenantType tenantType = imtbase::TT_ORGANIZATION;
	const QByteArray tenantId = imtgql::GetDataTenantId(*gqlContextPtr, tenantType);
	scopeParamPtr->SetText(QString::fromUtf8(imtauth::IUserRecentAction::MakeScope(gqlContextPtr->GetProductId(), tenantType, tenantId)));

	const QByteArrayList viewAllPermissions{QByteArrayLiteral("/WorkspaceManagement/ViewAllUserActions")};
	const bool withinBoundary = !gqlContextPtr->HasPermissionBoundary()
				|| imtauth::IsPermissionPathDeclared(gqlContextPtr->GetPermissionBoundary(), viewAllPermissions.front());
	const bool viewAllUserActions = withinBoundary && (userInfoPtr->IsAdmin()
				|| (m_checkPermissionCompPtr.IsValid()
					&& imtservergql::CheckUserPermissions(*gqlContextPtr, *m_checkPermissionCompPtr, viewAllPermissions)));
	if (!viewAllUserActions){
		auto* groupFilterPtr = new imtauth::CUserGroupFilter();
		const auto* identifiableUserPtr = dynamic_cast<const imtauth::CIdentifiableUserInfo*>(userInfoPtr);
		groupFilterPtr->SetUserId(identifiableUserPtr != nullptr ? identifiableUserPtr->GetObjectUuid() : gqlContextPtr->GetUserId());
		groupFilterPtr->SetGroupIds(userInfoPtr->GetGroups());
		filterParamsPtr->SetEditableParameter("GroupFilter", groupFilterPtr, true);
	}
}


} // namespace imtauth


