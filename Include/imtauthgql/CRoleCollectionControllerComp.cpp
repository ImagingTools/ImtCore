// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthgql/CRoleCollectionControllerComp.h>

// ACF includes
#include <iqt/iqt.h>
#include <iprm/CTextParam.h>

// ImtCore includes
#include <GeneratedFiles/imtbasesdl/SDL/1.0/CPP/ImtCollection.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/Roles.h>
#include <imtbase/CComplexCollectionFilterHelper.h>
#include <imtcol/imtcol.h>
#include <imtauth/CRole.h>
#include <imtauth/CRoleDocumentValidatorComp.h>
#include <imtauth/imtauth.h>
#include <imtauthgql/imtauthgql.h>
#include <imtauthgql/CAssignmentCollector.h>


namespace imtauthgql
{


// protected methods

bool CRoleCollectionControllerComp::FillObjectFromRepresentation(
			const sdl::V1_0::imtauth::CRoleData& roleDataRepresentation,
			istd::IChangeable& object,
			QByteArray& objectId,
			QString& errorMessage) const
{
	imtauth::CIdentifiableRoleInfo* roleInfoPtr = dynamic_cast<imtauth::CIdentifiableRoleInfo*>(&object);
	if (roleInfoPtr == nullptr){
		errorMessage = QStringLiteral("Unable to create representation from object. Error: Object is invalid");
		SendErrorMessage(0, errorMessage, "CRoleCollectionControllerComp");

		return false;
	}

	QByteArray roleId;
	if (roleDataRepresentation.roleId){
		roleId = *roleDataRepresentation.roleId;
	}

	if (roleId.isEmpty()){
		errorMessage = QStringLiteral("Role-ID can't be empty!");
		return false;
	}

	roleInfoPtr->SetRoleId(roleId);

	QByteArray productId;
	if (roleDataRepresentation.productId){
		productId = *roleDataRepresentation.productId;
	}

	roleInfoPtr->SetProductId(productId);

	QString roleName;
	if (roleDataRepresentation.name){
		roleName = *roleDataRepresentation.name;
	}
	roleInfoPtr->SetRoleName(roleName);

	QString roleDescription;
	if (roleDataRepresentation.description){
		roleDescription = *roleDataRepresentation.description;
	}
	roleInfoPtr->SetRoleDescription(roleDescription);

	const imtauth::IRoleInfoProvider* roleProviderPtr = roleInfoPtr->GetParentRolesProvider();
	for (const QByteArray& parentRoleId : CAssignmentCollector::GetDirectIds(roleDataRepresentation.parentRoles)){
		if (imtauth::CreatesRoleCycle(roleProviderPtr, objectId, parentRoleId)){
			QString parentRoleName = QString::fromUtf8(parentRoleId);
			imtauth::IRoleUniquePtr parentRolePtr = roleProviderPtr != nullptr ? roleProviderPtr->GetRole(parentRoleId) : imtauth::IRoleUniquePtr();
			if (parentRolePtr.IsValid()){
				parentRoleName = parentRolePtr->GetRoleName();
			}
			errorMessage = QStringLiteral("Role '%1' cannot be a parent role: it would create a cycle").arg(parentRoleName);

			return false;
		}

		roleInfoPtr->IncludeRole(parentRoleId);
	}

	roleInfoPtr->SetLocalPermissions(CAssignmentCollector::GetDirectIds(roleDataRepresentation.permissions));

	bool isGuest = bool(roleDataRepresentation.isGuest && *roleDataRepresentation.isGuest);
	roleInfoPtr->SetGuest(isGuest);

	bool isDefault = bool(roleDataRepresentation.isDefault && *roleDataRepresentation.isDefault);
	roleInfoPtr->SetDefault(isDefault);

	if (isGuest || isDefault){
		if (m_gqlRequestProviderCompPtr.IsValid()){
			const imtgql::IGqlRequest* gqlRequestPtr = m_gqlRequestProviderCompPtr->GetGqlRequest();
			if (gqlRequestPtr != nullptr){
				const imtgql::IGqlContext* gqlContextPtr = gqlRequestPtr->GetRequestContext();
				if (gqlContextPtr != nullptr){
					if (!gqlContextPtr->GetUserInfo()->IsAdmin()){
						errorMessage = QStringLiteral("Only the admin can change the default/guest role");
						return false;
					}
				}
			}
		}
	}

	return true;
}


// reimplemented (sdl::V1_0::imtbase::CImtCollectionGqlHandlerCompBase)

sdl::V1_0::imtbase::CVisualStatus CRoleCollectionControllerComp::OnGetObjectVisualStatus(
			const sdl::V1_0::imtbase::CGetObjectVisualStatusGqlRequest& getObjectVisualStatusRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtbase::CVisualStatus response = BaseClass::OnGetObjectVisualStatus(getObjectVisualStatusRequest, gqlRequest, errorMessage);
	if (!errorMessage.isEmpty()){
		return sdl::V1_0::imtbase::CVisualStatus();
	}

	if (!response.text.has_value()){
		Q_ASSERT(false);
		return response;
	}

	if (response.text->isEmpty()){
		response.text = "<no name>";
	}

	QByteArray languageId;
	const imtgql::IGqlContext* gqlContextPtr = getObjectVisualStatusRequest.GetRequestContext();
	if (gqlContextPtr != nullptr){
		languageId = gqlContextPtr->GetLanguageId();
	}

	QString translation = iqt::GetTranslation(
				m_translationManagerCompPtr.GetPtr(),
				QString(QT_TR_NOOP("Roles")).toUtf8(),
				languageId,
				"CRoleCollectionControllerComp");
	response.text = translation + QByteArrayLiteral(" / ") + *response.text;
	return response;
}


sdl::V1_0::imtbase::CGetElementMetaInfoPayload CRoleCollectionControllerComp::OnGetElementMetaInfo(
			const sdl::V1_0::imtbase::CGetElementMetaInfoGqlRequest& getElementMetaInfoRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& errorMessage) const
{
	sdl::V1_0::imtbase::CGetElementMetaInfoPayload response;
	sdl::V1_0::imtbase::GetElementMetaInfoRequestArguments arguments = getElementMetaInfoRequest.GetRequestedArguments();
	QByteArray objectId;
	if (arguments.input->elementId){
		objectId = *arguments.input->elementId;
	}

	QByteArray productId = gqlRequest.GetHeader("productId");

	sdl::V1_0::imtbase::CElementMetaInfo elementMetaInfo;
	imtsdl::TElementList<sdl::V1_0::imtbase::CParameter> infoParams;

	imtbase::IObjectCollection::DataPtr dataPtr;
	if (m_objectCollectionCompPtr->GetObjectData(objectId, dataPtr)){
		const imtauth::IRole* roleInfoPtr = dynamic_cast<const imtauth::IRole*>(dataPtr.GetPtr());
		if (roleInfoPtr == nullptr){
			errorMessage = QT_TR_NOOP("Unable to get a role info");
			return response;
		}

		sdl::V1_0::imtbase::CParameter parentRolesParameter;
		parentRolesParameter.id = QByteArrayLiteral("ParentRoles");
		parentRolesParameter.typeId = QByteArrayLiteral("TextList");
		parentRolesParameter.name = QStringLiteral("Parent Roles");

		QByteArrayList parentRolesIds = roleInfoPtr->GetIncludedRoles();

		if (parentRolesIds.isEmpty()){
			parentRolesParameter.data = QStringLiteral("No parent roles");
		}
		else{
			QString parentRolesData;
			for (const QByteArray& parentRoleId : parentRolesIds){
				imtbase::IObjectCollection::DataPtr parentDataPtr;
				if (m_objectCollectionCompPtr->GetObjectData(parentRoleId, parentDataPtr)){
					const imtauth::IRole* parentRoleInfoPtr = dynamic_cast<const imtauth::IRole*>(parentDataPtr.GetPtr());
					if (parentRoleInfoPtr != nullptr){
						QString parentRoleName = parentRoleInfoPtr->GetRoleName();
						parentRolesData += parentRoleName + "\n";
					}
				}
			}
			parentRolesParameter.data = parentRolesData;
		}

		infoParams << parentRolesParameter;

		sdl::V1_0::imtbase::CParameter permissionsParameter;
		permissionsParameter.id = QByteArrayLiteral("Permissions");
		permissionsParameter.typeId = QByteArrayLiteral("TextList");
		permissionsParameter.name = QStringLiteral("Permissions");

		imtauth::IRole::FeatureIds permissionsIds = roleInfoPtr->GetPermissions();
		if (permissionsIds.isEmpty()){
			permissionsParameter.data = QStringLiteral("No permissions");
		}
		else{
			QString permissionsData;
			for (const QByteArray& permissionId : permissionsIds){
				permissionsData += permissionId + "\n";
			}

			permissionsParameter.data = permissionsData;
		}

		infoParams << permissionsParameter;
	}

	elementMetaInfo.infoParams = infoParams;
	response.elementMetaInfo = elementMetaInfo;

	return response;
}


// reimplemented (sdl::V1_0::imtauth::CRoleCollectionControllerCompBase)

bool CRoleCollectionControllerComp::CreateRepresentationFromObject(
			const imtbase::IObjectCollectionIterator& objectCollectionIterator,
			const sdl::V1_0::imtauth::CRolesListGqlRequest& rolesListRequest,
			sdl::V1_0::imtauth::CRoleItemData& representationObject,
			QString& errorMessage) const
{
	QByteArray objectId = objectCollectionIterator.GetObjectId();

	const imtauth::IRole* roleInfoPtr = nullptr;
	imtbase::IObjectCollection::DataPtr roleDataPtr;
	if (objectCollectionIterator.GetObjectData(roleDataPtr)){
		roleInfoPtr = dynamic_cast<const imtauth::IRole*>(roleDataPtr.GetPtr());
	}

	if (roleInfoPtr == nullptr){
		errorMessage = QStringLiteral("Unable to create representation from object '%1'").arg(objectId);
		SendErrorMessage(0, errorMessage, "CRoleCollectionControllerComp");

		return false;
	}

	sdl::V1_0::imtauth::RolesListRequestInfo requestInfo = rolesListRequest.GetRequestInfo();

	if (requestInfo.items.isIdRequested){
		representationObject.id = QByteArray(objectId);
	}

	if (requestInfo.items.isRoleNameRequested){
		representationObject.roleName = QString(roleInfoPtr->GetRoleName());
	}

	if (requestInfo.items.isRoleIdRequested){
		representationObject.roleId = QByteArray(roleInfoPtr->GetRoleId());
	}

	if (requestInfo.items.isRoleDescriptionRequested){
		representationObject.roleDescription = QString(roleInfoPtr->GetRoleDescription());
	}

	if (requestInfo.items.isParentRolesRequested){
		representationObject.parentRoles = QByteArray(roleInfoPtr->GetIncludedRoles().join(';'));
	}

	if (requestInfo.items.isProductIdRequested){
		representationObject.productId = QByteArray(roleInfoPtr->GetProductId());
	}

	if (requestInfo.items.isTypeIdRequested){
		representationObject.typeId = objectCollectionIterator.GetObjectTypeId();
	}

	if (requestInfo.items.isAddedRequested){
		representationObject.added = imtcol::CCollectionRepresentationConverter::ToIsoUtcText(imtcol::CCollectionRepresentationConverter::GetElementTime(objectCollectionIterator, "Added"));
	}

	if (requestInfo.items.isLastModifiedRequested){
		representationObject.lastModified = imtcol::CCollectionRepresentationConverter::ToIsoUtcText(imtcol::CCollectionRepresentationConverter::GetElementTime(objectCollectionIterator, "LastModified"));
	}

	return true;
}


istd::IChangeableUniquePtr CRoleCollectionControllerComp::CreateObjectFromRepresentation(
			const sdl::V1_0::imtauth::CRoleData& roleDataRepresentation,
			QByteArray& newObjectId,
			QString& errorMessage) const
{
	if (!m_roleInfoFactCompPtr.IsValid()){
		errorMessage = QStringLiteral("Unable to create object from representation. Error: Attribute 'm_roleInfoFactCompPtr' was not set");
		SendErrorMessage(0, errorMessage, "CRoleCollectionControllerComp");

		return nullptr;
	}

	imtauth::IRoleUniquePtr roleInstancePtr = m_roleInfoFactCompPtr.CreateInstance();
	if (!roleInstancePtr.IsValid()){
		errorMessage = QStringLiteral("Unable to create role instance. Error: Invalid object");
		SendErrorMessage(0, errorMessage, "CRoleCollectionControllerComp");

		return nullptr;
	}

	imtauth::CIdentifiableRoleInfo* roleInfoPtr = dynamic_cast<imtauth::CIdentifiableRoleInfo*>(roleInstancePtr.GetPtr());
	if (roleInfoPtr == nullptr){
		errorMessage = QStringLiteral("Unable to cast role instance to identifable object. Error: Invalid object");
		SendErrorMessage(0, errorMessage, "CRoleCollectionControllerComp");

		return nullptr;
	}

	QByteArray id;
	if (roleDataRepresentation.id){
		id = *roleDataRepresentation.id;
	}
	if (id.isEmpty()){
		id = QUuid::createUuid().toString(QUuid::WithoutBraces).toUtf8();
	}

	roleInfoPtr->SetObjectUuid(id);
	newObjectId = id;

	if (!FillObjectFromRepresentation(roleDataRepresentation, *roleInfoPtr, newObjectId, errorMessage)){
		return nullptr;
	}

	return roleInstancePtr;
}


bool CRoleCollectionControllerComp::CreateRepresentationFromObject(
			const istd::IChangeable& data,
			const sdl::V1_0::imtauth::CRoleItemGqlRequest& /* roleItemRequest */,
			sdl::V1_0::imtauth::CRoleData& representationPayload,
			QString& errorMessage) const
{
	const imtauth::CIdentifiableRoleInfo* roleInfoPtr = dynamic_cast<const imtauth::CIdentifiableRoleInfo*>(&data);
	if (roleInfoPtr == nullptr){
		errorMessage = QStringLiteral("Unable to create representation from object. Error: Object is invalid");
		SendErrorMessage(0, errorMessage, "CRoleCollectionControllerComp");

		return false;
	}

	QByteArray id = roleInfoPtr->GetObjectUuid();
	representationPayload.id = QByteArray(id);

	QByteArray roleId = roleInfoPtr->GetRoleId();
	representationPayload.roleId = QByteArray(roleId);

	QByteArray productId = roleInfoPtr->GetProductId();
	representationPayload.productId = QByteArray(productId);

	QString name = roleInfoPtr->GetRoleName();
	representationPayload.name = QString(name);

	QString description = roleInfoPtr->GetRoleDescription();
	representationPayload.description = QString(description);

	representationPayload.isDefault = bool(roleInfoPtr->IsDefault());
	representationPayload.isGuest = bool(roleInfoPtr->IsGuest());

	CAssignmentCollector collector;
	collector.CollectRole(*roleInfoPtr, id, nullptr);
	collector.FillRole(representationPayload);

	return true;
}


void CRoleCollectionControllerComp::SetAdditionalFilters(
			const imtgql::CGqlRequest& gqlRequest,
			const imtgql::CGqlParamObject& /*viewParamsGql*/,
			iprm::CParamsSet* filterParamsPtr) const
{
	if (filterParamsPtr == nullptr){
		return;
	}

	// Only a superuser may look at the roles of another product or of all products
	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	const imtauth::IUserInfo* userInfoPtr = gqlContextPtr != nullptr ? gqlContextPtr->GetUserInfo() : nullptr;
	const bool isBound = userInfoPtr != nullptr && !userInfoPtr->IsAdmin();
	QByteArray productId = isBound ? gqlContextPtr->GetProductId() : GetInputArgumentFromRequest(gqlRequest, "productId").toByteArray();
	if (productId.isEmpty() && gqlContextPtr != nullptr){
		productId = gqlContextPtr->GetProductId();
	}
	if (productId.isEmpty() && !isBound){
		return;
	}

	istd::TDelPtr<iprm::CIdParam> productFilterPtr(new iprm::CIdParam());
	productFilterPtr->SetId(productId);
	filterParamsPtr->SetEditableParameter(imtauth::s_roleProductFilterId, productFilterPtr.PopPtr(), true);
}


bool CRoleCollectionControllerComp::OnBeforeRemoveElements(const QByteArrayList& elementIds, const ::imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const
{
	return CheckObjectAccess(gqlRequest, elementIds, imtauth::IDocumentShareInfo::DAL_OWNER, errorMessage)
				&& BaseClass::OnBeforeRemoveElements(elementIds, gqlRequest, errorMessage);
}


void CRoleCollectionControllerComp::SetAdditionalFilters(
			const imtgql::CGqlRequest& gqlRequest,
			imtbase::CComplexCollectionFilter& complexFilter) const
{
	QByteArray productId = GetInputArgumentFromRequest(gqlRequest, "productId").toByteArray();
	if (productId.isEmpty()){
		SendErrorMessage(0, "Unable to set product-ID to collection filter", "CRoleCollectionControllerComp");
		return;
	}

	imtbase::IComplexCollectionFilter::FieldFilter fieldFilter;
	fieldFilter.fieldId = "ProductId";
	fieldFilter.filterValue = productId;

	complexFilter.AddFieldFilter(fieldFilter);
}


bool CRoleCollectionControllerComp::CheckPermissions(const imtgql::CGqlRequest& gqlRequest, QString& errorMessage) const
{
	if (!CheckAdministeredProducts(gqlRequest, errorMessage)){
		return false;
	}

	// The roles a user other than a superuser sees are the roles of the product of the request: without one there are none
	const imtgql::IGqlContext* requestContextPtr = gqlRequest.GetRequestContext();
	const imtauth::IUserInfo* requestUserPtr = requestContextPtr != nullptr ? requestContextPtr->GetUserInfo() : nullptr;
	if (requestUserPtr != nullptr && !requestUserPtr->IsAdmin() && requestContextPtr->GetProductId().isEmpty()){
		errorMessage = QStringLiteral("The product of the request is not known");

		return false;
	}

	QByteArray commandId = gqlRequest.GetCommandId();

	// A role the user holds in the current tenant, delegated ones included, is always readable.
	QByteArrayList availableRoleIds;
	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	if (gqlContextPtr != nullptr){
		const imtauth::IUserInfo* userInfoPtr = gqlContextPtr->GetUserInfo();
		if (userInfoPtr != nullptr){
			availableRoleIds = GetEffectiveUserRoles(
						gqlContextPtr->GetUserId(),
						*userInfoPtr,
						gqlContextPtr->GetTenantId(),
						gqlContextPtr->GetProductId(),
						m_bindingManagerCompPtr.GetPtr(),
						m_delegatedAccessCompPtr.GetPtr());
		}
	}

	QByteArray roleId;
	if (commandId == sdl::V1_0::imtauth::CRoleItemGqlRequest::GetCommandId()){
		sdl::V1_0::imtauth::CRoleItemGqlRequest roleItemGqlRequest(gqlRequest, false);
		if (roleItemGqlRequest.IsValid()){
			auto arguments = roleItemGqlRequest.GetRequestedArguments();
			if (arguments.input.HasValue()){
				if (arguments.input->id.HasValue()){
					roleId = *arguments.input->id;
				}
			}
		}
	}
	else if (commandId == sdl::V1_0::imtbase::CGetObjectTypeIdGqlRequest::GetCommandId()){
		roleId = ExtractObjectIdFromGetObjectTypeIdGqlRequest(gqlRequest);
	}
	else if (commandId == sdl::V1_0::imtbase::CGetObjectDataGqlRequest::GetCommandId()){
		roleId = ExtractObjectIdFromGetObjectDataGqlRequest(gqlRequest);
	}

	if (availableRoleIds.contains(roleId)){
		return true;
	}

	// Session snapshots keep computed permissions but deliberately detach their temporary
	// group provider. Resolve group-held roles against the live provider for this one item
	// read, without restoring providers on the session or granting RolesList access.
	if (commandId == sdl::V1_0::imtauth::CRoleItemGqlRequest::GetCommandId()
				&& !roleId.isEmpty() && requestUserPtr != nullptr && !requestUserPtr->GetGroups().isEmpty()
				&& !requestContextPtr->GetTenantId().isEmpty() && !requestContextPtr->HasPermissionBoundary()
				&& m_bindingManagerCompPtr.IsValid() && m_userGroupProviderCompPtr.IsValid()){
		imtauth::CIdentifiableUserInfo userWithGroups;
		if (userWithGroups.CopyFrom(*requestUserPtr)){
			userWithGroups.SetUserGroupProvider(m_userGroupProviderCompPtr.GetPtr());
			const QByteArray tenantId = requestContextPtr->GetTenantId();
			const QByteArray productId = requestContextPtr->GetProductId();
			auto* bindingManagerPtr = m_bindingManagerCompPtr.GetPtr();
			istd::IChangeableUniquePtr adaptedPtr;
			bool isComplete = true;
			const auto& adaptedUser = GetTenantAdaptedUser(requestContextPtr->GetUserId(), userWithGroups,
						tenantId, productId, bindingManagerPtr, nullptr, adaptedPtr, &isComplete);
			const QByteArrayList roles = GetTenantUserRoles(adaptedUser, tenantId, productId, bindingManagerPtr, &isComplete);
			if (isComplete && roles.contains(roleId)){
				return true;
			}
		}
	}

	return BaseClass::CheckPermissions(gqlRequest, errorMessage);
}


bool CRoleCollectionControllerComp::UpdateObjectFromRepresentationRequest(
			const imtgql::CGqlRequest& rawGqlRequest,
			const sdl::V1_0::imtauth::CRoleUpdateGqlRequest& roleUpdateRequest,
			istd::IChangeable& object,
			QString& errorMessage) const
{
	sdl::V1_0::imtauth::RoleUpdateRequestArguments arguments = roleUpdateRequest.GetRequestedArguments();
	if (!arguments.input || !arguments.input->item.has_value()){
		errorMessage = QStringLiteral("The input with an item is required");
		return false;
	}

	sdl::V1_0::imtauth::CRoleData roleDataRepresentation = *roleUpdateRequest.GetRequestedArguments().input->item;
	imtauth::CIdentifiableRoleInfo* roleInfoPtr = dynamic_cast<imtauth::CIdentifiableRoleInfo*>(&object);
	if (roleInfoPtr == nullptr){
		errorMessage = QStringLiteral("Unable to cast role instance to identifable object. Error: Invalid object");
		SendErrorMessage(0, errorMessage, "CRoleCollectionControllerComp");

		return false;
	}

	const QByteArrayList previousPermissions = roleInfoPtr->GetPermissions();

	QByteArrayList includedRole = roleInfoPtr->GetIncludedRoles();
	for (const QByteArray& roleId : includedRole){
		roleInfoPtr->ExcludeRole(roleId);
	}

	const QByteArray storedProductId = roleInfoPtr->GetProductId();

	QByteArray objectId = roleInfoPtr->GetObjectUuid();
	if (!FillObjectFromRepresentation(roleDataRepresentation, object, objectId, errorMessage)){
		return false;
	}

	if (roleInfoPtr->GetProductId().isEmpty()){
		roleInfoPtr->SetProductId(storedProductId);
	}
	else if (roleInfoPtr->GetProductId() != storedProductId){
		errorMessage = QStringLiteral("The product of a role cannot be changed");

		return false;
	}

	if (!CheckGrantedPermissions(rawGqlRequest.GetRequestContext(), previousPermissions, roleInfoPtr->GetPermissions(), errorMessage)){
		return false;
	}

	return ValidateRoleForTenant(rawGqlRequest, *roleInfoPtr, objectId, errorMessage);
}


istd::IChangeableUniquePtr CRoleCollectionControllerComp::CreateObjectFromRequest(
			const imtgql::CGqlRequest& gqlRequest,
			QByteArray& newObjectId,
			QString& errorMessage) const
{
	istd::IChangeableUniquePtr objectPtr = BaseClass::CreateObjectFromRequest(gqlRequest, newObjectId, errorMessage);
	if (!objectPtr.IsValid()){
		return nullptr;
	}

	const imtauth::IRole* roleInfoPtr = dynamic_cast<const imtauth::IRole*>(objectPtr.GetPtr());
	if (roleInfoPtr == nullptr || !ValidateRoleForTenant(gqlRequest, *roleInfoPtr, newObjectId, errorMessage)){
		return nullptr;
	}

	if (!CheckAdministeredProduct(gqlRequest.GetRequestContext(), roleInfoPtr->GetProductId(), errorMessage)
				|| !CheckGrantedPermissions(gqlRequest.GetRequestContext(), QByteArrayList(), roleInfoPtr->GetPermissions(), errorMessage)){
		return nullptr;
	}

	return objectPtr;
}


bool CRoleCollectionControllerComp::CheckObjectData(const imtgql::CGqlRequest& gqlRequest, const QByteArray& objectId, const istd::IChangeable& object, QString& errorMessage) const
{
	const imtauth::IRole* roleInfoPtr = dynamic_cast<const imtauth::IRole*>(&object);
	if (roleInfoPtr == nullptr){
		errorMessage = QStringLiteral("Invalid role data");

		return false;
	}

	if (!CheckAdministeredProduct(gqlRequest.GetRequestContext(), roleInfoPtr->GetProductId(), errorMessage)){
		return false;
	}

	QByteArrayList previousPermissions;
	bool wasGuest = false;
	bool wasDefault = false;
	imtbase::IObjectCollection::DataPtr storedDataPtr;
	if (!objectId.isEmpty() && m_objectCollectionCompPtr->GetObjectData(objectId, storedDataPtr)){
		const imtauth::IRole* storedRolePtr = dynamic_cast<const imtauth::IRole*>(storedDataPtr.GetPtr());
		if (storedRolePtr == nullptr || storedRolePtr->GetProductId() != roleInfoPtr->GetProductId()){
			errorMessage = QStringLiteral("The product of a role cannot be changed");

			return false;
		}
		previousPermissions = storedRolePtr->GetPermissions();
		wasGuest = storedRolePtr->IsGuest();
		wasDefault = storedRolePtr->IsDefault();
	}

	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	const imtauth::IUserInfo* userInfoPtr = gqlContextPtr != nullptr ? gqlContextPtr->GetUserInfo() : nullptr;
	if ((userInfoPtr == nullptr || !userInfoPtr->IsAdmin()) && (roleInfoPtr->IsGuest() != wasGuest || roleInfoPtr->IsDefault() != wasDefault)){
		errorMessage = QStringLiteral("Only the admin can change the default/guest role");

		return false;
	}

	return CheckGrantedPermissions(gqlContextPtr, previousPermissions, roleInfoPtr->GetPermissions(), errorMessage)
				&& ValidateRoleForTenant(gqlRequest, *roleInfoPtr, objectId, errorMessage);
}


bool CRoleCollectionControllerComp::CheckObjectAccess(
			const imtgql::CGqlRequest& gqlRequest,
			const QByteArrayList& objectIds,
			imtauth::IDocumentShareInfo::AccessLevel accessLevel,
			QString& errorMessage) const
{
	if (!BaseClass::CheckObjectAccess(gqlRequest, objectIds, accessLevel, errorMessage)){
		return false;
	}

	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	const imtauth::IUserInfo* userInfoPtr = gqlContextPtr != nullptr ? gqlContextPtr->GetUserInfo() : nullptr;
	if (userInfoPtr == nullptr || userInfoPtr->IsAdmin()){
		return true;
	}

	for (const QByteArray& objectId : objectIds){
		imtbase::IObjectCollection::DataPtr dataPtr;
		const imtauth::IRole* roleInfoPtr = m_objectCollectionCompPtr->GetObjectData(objectId, dataPtr) ? dynamic_cast<const imtauth::IRole*>(dataPtr.GetPtr()) : nullptr;
		QString productErrorMessage;
		if (roleInfoPtr == nullptr || !CheckAdministeredProduct(gqlContextPtr, roleInfoPtr->GetProductId(), productErrorMessage)){
			// The objects of other products are reported as missing, like those of other organizations
			errorMessage = QStringLiteral("Object does not exist");

			return false;
		}
	}

	return true;
}


// reimplemented (icomp::CComponentBase)

void CRoleCollectionControllerComp::OnComponentCreated()
{
	BaseClass::OnComponentCreated();

	m_idParamRepresentationControllerPtr.SetPtr(new imtserverapp::CIdParamRepresentationController("ParentListFilter"));
	RegisterFilterToSelectionParams(m_idParam, *m_idParamRepresentationControllerPtr);
}


// private methods

bool CRoleCollectionControllerComp::ValidateRoleForTenant(
			const imtgql::CGqlRequest& gqlRequest,
			const imtauth::IRole& role,
			const QByteArray& objectId,
			QString& errorMessage) const
{
	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	imtbase::TenantType tenantType = imtbase::TT_ORGANIZATION;
	const QByteArray tenantId = gqlContextPtr != nullptr ? imtgql::GetDataTenantId(*gqlContextPtr, tenantType) : QByteArray();
	const QByteArray languageId = gqlContextPtr != nullptr ? gqlContextPtr->GetLanguageId() : QByteArray();
	const iqt::ITranslationManager* translationManagerPtr = m_translationManagerCompPtr.GetPtr();

	if (!imtauth::CRoleDocumentValidatorComp::CheckRoleIdUnique(
				*m_objectCollectionCompPtr,
				objectId,
				role.GetRoleId(),
				role.GetProductId(),
				tenantId,
				tenantType,
				errorMessage,
				translationManagerPtr,
				languageId)){
		return false;
	}

	if (!imtauth::CRoleDocumentValidatorComp::CheckParentRolesInTenant(*m_objectCollectionCompPtr, role.GetIncludedRoles(), tenantId, tenantType, errorMessage, translationManagerPtr, languageId)){
		return false;
	}

	return imtauth::CRoleDocumentValidatorComp::CheckParentRolesInProduct(*m_objectCollectionCompPtr, role.GetIncludedRoles(), role.GetProductId(), errorMessage, translationManagerPtr, languageId);
}


} // namespace imtauth

