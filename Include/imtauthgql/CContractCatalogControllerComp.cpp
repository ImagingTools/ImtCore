// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#include <imtauthgql/CContractCatalogControllerComp.h>


// STL includes
#include <algorithm>

// ImtCore includes
#include <imtauth/IUserInfo.h>
#include <imtbase/imtbase.h>
#include <imtsdl/imtsdl.h>
#include <imtsdl/TElementList.h>
#include <imtauthgql/TenantAccess.h>
#include <imtauthgql/imtauthgql.h>
#include <imtgql/IGqlContext.h>
#include <imtgql/imtgql.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/ContractCatalogs.h>


namespace imtauthgql
{


namespace sdlauth = sdl::V1_0::imtauth;


namespace
{


const QByteArrayList s_viewCatalogPermissions = {s_viewContractsPermission, s_editContractsPermission, s_editPartyRolesPermission, s_editContractTypesPermission};


} // anonymous namespace


// protected methods

// reimplemented (sdl::V1_0::imtauth::CContractCatalogsGqlHandlerCompBase)

sdlauth::CGetPartyRolesPayload CContractCatalogControllerComp::OnGetPartyRoles(
			const sdlauth::CGetPartyRolesGqlRequest& getPartyRolesRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	sdlauth::CGetPartyRolesPayload response;

	const sdlauth::GetPartyRolesRequestArguments arguments = getPartyRolesRequest.GetRequestedArguments();
	const QByteArray tenantId = arguments.input ? arguments.input->tenantId.value_or(QByteArray()) : QByteArray();
	const bool includeArchived = arguments.input ? arguments.input->includeArchived.value_or(false) : false;

	QString accessError;
	if (!HasTenantManageAccess(*m_tenantManagerCompPtr, m_membershipManagerCompPtr.GetPtr(), gqlRequest, tenantId, s_viewCatalogPermissions, accessError)){
		response.errorMessage = accessError;

		return response;
	}

	bool isRead = false;
	const imtauth::PartyRoleInfoList roles = m_roleCatalogCompPtr->GetRoles(tenantId, includeArchived, &isRead);
	if (!isRead){
		response.errorMessage = QStringLiteral("The roles of the organization could not be read");

		return response;
	}

	const QByteArray languageId = imtgql::GetRequestLanguageId(gqlRequest);

	// What a template gives is computed from the roles of the organization in the product of the request:
	// only the roles the templates give are read, once
	const QByteArray productId = imtgql::GetRequestProductId(gqlRequest);
	QByteArrayList templateRoleIds;
	for (const imtauth::IPartyRoleInfoSharedPtr& rolePtr : roles){
		if (rolePtr->GetTemplateProductId() != productId){
			continue;
		}

		for (const QByteArray& grantedRoleId : rolePtr->GetGrantedRoleIds()){
			if (!templateRoleIds.contains(grantedRoleId)){
				templateRoleIds.append(grantedRoleId);
			}
		}
	}

	QHash<QByteArray, QByteArrayList> grantablePermissions;
	if (m_contractManagerCompPtr.IsValid() && !templateRoleIds.isEmpty()){
		imtauth::ContractGrantableRoles grantableRoles;
		QString grantableError;
		if (m_contractManagerCompPtr->GetGrantableRoles(CreateActor(gqlRequest, tenantId, productId), grantableRoles, grantableError, &templateRoleIds)){
			for (const imtauth::ContractGrantableRole& grantableRole : std::as_const(grantableRoles)){
				grantablePermissions.insert(grantableRole.roleId, grantableRole.permissionIds);
			}
		}
	}

	response.roles.Emplace();
	for (const imtauth::IPartyRoleInfoSharedPtr& rolePtr : roles){
		const bool isSystem = rolePtr->GetOwnerTenantId().isEmpty();

		sdlauth::CPartyRole roleData;
		roleData.roleId = rolePtr->GetRoleId();
		roleData.name = isSystem ? imtbase::TranslateAttributeText(m_translationManagerCompPtr.GetPtr(), rolePtr->GetName(), languageId) : rolePtr->GetName();
		roleData.description = isSystem ? imtbase::TranslateAttributeText(m_translationManagerCompPtr.GetPtr(), rolePtr->GetDescription(), languageId) : rolePtr->GetDescription();
		roleData.ownerTenantId = rolePtr->GetOwnerTenantId();
		roleData.isPartyRole = (rolePtr->GetApplicability() & imtauth::IPartyRoleInfo::RA_PARTY) != 0;
		roleData.isLinkRole = (rolePtr->GetApplicability() & imtauth::IPartyRoleInfo::RA_LINK) != 0;
		roleData.pairedRoleId = rolePtr->GetPairedRoleId();
		roleData.templateProductId = rolePtr->GetTemplateProductId();
		roleData.grantedRoleIds = imtsdl::ToElementList(rolePtr->GetGrantedRoleIds());

		QByteArrayList templatePermissionIds;
		if (rolePtr->GetTemplateProductId() == productId){
			for (const QByteArray& grantedRoleId : rolePtr->GetGrantedRoleIds()){
				templatePermissionIds += grantablePermissions.value(grantedRoleId);
			}

			std::sort(templatePermissionIds.begin(), templatePermissionIds.end());
			templatePermissionIds.erase(std::unique(templatePermissionIds.begin(), templatePermissionIds.end()), templatePermissionIds.end());
		}

		roleData.templatePermissionIds = imtsdl::ToElementList(templatePermissionIds);
		roleData.isTemplateAutoGiven = rolePtr->IsTemplateAutoGiven();
		roleData.isArchived = rolePtr->IsArchived();
		roleData.isSystem = isSystem;
		response.roles->push_back(roleData);
	}

	return response;
}


sdlauth::CGetPartyRoleGrantableRolesPayload CContractCatalogControllerComp::OnGetPartyRoleGrantableRoles(
			const sdlauth::CGetPartyRoleGrantableRolesGqlRequest& getPartyRoleGrantableRolesRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	sdlauth::CGetPartyRoleGrantableRolesPayload response;

	const sdlauth::GetPartyRoleGrantableRolesRequestArguments arguments = getPartyRoleGrantableRolesRequest.GetRequestedArguments();
	const QByteArray tenantId = arguments.input ? arguments.input->tenantId.value_or(QByteArray()) : QByteArray();

	QString error;
	if (!HasTenantManageAccess(*m_tenantManagerCompPtr, m_membershipManagerCompPtr.GetPtr(), gqlRequest, tenantId, s_viewCatalogPermissions, error)){
		response.errorMessage = error;

		return response;
	}

	imtauth::ContractGrantableRoles roles;
	if (!m_contractManagerCompPtr.IsValid()){
		response.errorMessage = QStringLiteral("The roles of the organization are not available");

		return response;
	}

	if (!m_contractManagerCompPtr->GetGrantableRoles(CreateActor(gqlRequest, tenantId, imtgql::GetRequestProductId(gqlRequest)), roles, error)){
		response.errorMessage = TranslateContractManagerMessage(m_translationManagerCompPtr.GetPtr(), gqlRequest, error);

		return response;
	}

	response.roles.Emplace();
	for (const imtauth::ContractGrantableRole& role : std::as_const(roles)){
		sdlauth::CPartyRoleGrantableRole roleData;
		roleData.roleId = role.roleId;
		roleData.name = role.name;
		roleData.description = role.description;
		roleData.permissionIds = imtsdl::ToElementList(role.permissionIds);
		roleData.excludedPermissionIds = imtsdl::ToElementList(role.excludedPermissionIds);
		response.roles->push_back(roleData);
	}

	return response;
}


sdlauth::CGetContractTypesPayload CContractCatalogControllerComp::OnGetContractTypes(
			const sdlauth::CGetContractTypesGqlRequest& getContractTypesRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	sdlauth::CGetContractTypesPayload response;

	const sdlauth::GetContractTypesRequestArguments arguments = getContractTypesRequest.GetRequestedArguments();
	const QByteArray tenantId = arguments.input ? arguments.input->tenantId.value_or(QByteArray()) : QByteArray();
	const bool includeArchived = arguments.input ? arguments.input->includeArchived.value_or(false) : false;

	QString accessError;
	if (!HasTenantManageAccess(*m_tenantManagerCompPtr, m_membershipManagerCompPtr.GetPtr(), gqlRequest, tenantId, s_viewCatalogPermissions, accessError)){
		response.errorMessage = accessError;

		return response;
	}

	bool isRead = false;
	const imtauth::ContractTypeInfoList types = m_typeCatalogCompPtr->GetTypes(tenantId, includeArchived, &isRead);
	if (!isRead){
		response.errorMessage = QStringLiteral("The types of contracts of the organization could not be read");

		return response;
	}

	const QByteArray languageId = imtgql::GetRequestLanguageId(gqlRequest);

	response.types.Emplace();
	for (const imtauth::IContractTypeInfoSharedPtr& typePtr : types){
		const bool isSystem = typePtr->GetOwnerTenantId().isEmpty();

		sdlauth::CContractType typeData;
		typeData.typeId = typePtr->GetTypeId();
		typeData.name = isSystem ? imtbase::TranslateAttributeText(m_translationManagerCompPtr.GetPtr(), typePtr->GetName(), languageId) : typePtr->GetName();
		typeData.description = isSystem ? imtbase::TranslateAttributeText(m_translationManagerCompPtr.GetPtr(), typePtr->GetDescription(), languageId) : typePtr->GetDescription();
		typeData.ownerTenantId = typePtr->GetOwnerTenantId();
		typeData.numberPrefix = typePtr->GetNumberPrefix();
		typeData.linkScheme = imtsdl::ConvertEnum<sdlauth::ContractLinkScheme>(typePtr->GetLinkScheme());
		typeData.starRoleId = typePtr->GetStarRoleId();
		typeData.termDays = typePtr->GetTermDays();
		typeData.autoRenew = typePtr->IsAutoRenew();
		typeData.renewalPeriodDays = typePtr->GetRenewalPeriodDays();
		typeData.renewalNoticeDays = typePtr->GetRenewalNoticeDays();
		typeData.terminationNoticeDays = typePtr->GetTerminationNoticeDays();
		typeData.isArchived = typePtr->IsArchived();
		typeData.isSystem = isSystem;

		bool hasOwnRoles = false;
		if (isSystem){
			imtauth::IContractTypeInfoUniquePtr systemTypePtr = m_typeCatalogCompPtr->GetType(typePtr->GetTypeId());
			hasOwnRoles = systemTypePtr.IsValid()
						&& (systemTypePtr->GetRoleSlots() != typePtr->GetRoleSlots() || systemTypePtr->GetStarRoleId() != typePtr->GetStarRoleId());
		}

		typeData.hasOwnRoles = hasOwnRoles;

		typeData.roleSlots.Emplace();
		for (const imtauth::IContractInfo::RoleSlot& slot : typePtr->GetRoleSlots()){
			sdlauth::CContractTypeRoleSlot slotData;
			slotData.roleId = slot.roleId;
			slotData.minCount = slot.minCount;
			slotData.maxCount = slot.maxCount;
			typeData.roleSlots->push_back(slotData);
		}

		typeData.allocationTemplates.Emplace();
		for (const imtauth::IContractTypeInfo::AllocationTemplate& allocationTemplate : typePtr->GetAllocationTemplates()){
			sdlauth::CContractAllocationTemplate templateData;
			templateData.grantorRoleId = allocationTemplate.grantorRoleId;
			templateData.granteeRoleId = allocationTemplate.granteeRoleId;
			templateData.productId = allocationTemplate.productId;
			templateData.permissionIds = imtsdl::ToElementList(allocationTemplate.permissionIds);
			typeData.allocationTemplates->push_back(templateData);
		}

		response.types->push_back(typeData);
	}

	return response;
}


sdlauth::CCatalogCommandPayload CContractCatalogControllerComp::OnSavePartyRole(
			const sdlauth::CSavePartyRoleGqlRequest& savePartyRoleRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	sdlauth::CCatalogCommandPayload response;
	response.success = false;

	const sdlauth::SavePartyRoleRequestArguments arguments = savePartyRoleRequest.GetRequestedArguments();
	const QByteArray tenantId = arguments.input ? arguments.input->tenantId.value_or(QByteArray()) : QByteArray();

	QString error;
	if (!HasTenantManageAccess(*m_tenantManagerCompPtr, m_membershipManagerCompPtr.GetPtr(), gqlRequest, tenantId, {s_editPartyRolesPermission}, error)){
		response.errorMessage = error;

		return response;
	}

	imtauth::IPartyRoleInfoUniquePtr rolePtr = m_roleFactoryCompPtr.CreateInstance();
	if (!rolePtr.IsValid() || !arguments.input->role){
		response.errorMessage = QStringLiteral("The role is missing");

		return response;
	}

	const sdlauth::CPartyRoleInput& input = *arguments.input->role;
	int applicability = 0;
	if (input.isPartyRole.value_or(true)){
		applicability |= imtauth::IPartyRoleInfo::RA_PARTY;
	}

	if (input.isLinkRole.value_or(true)){
		applicability |= imtauth::IPartyRoleInfo::RA_LINK;
	}

	rolePtr->SetRoleId(input.roleId.value_or(QByteArray()));
	rolePtr->SetName(input.name.value_or(QString()));
	rolePtr->SetDescription(input.description.value_or(QString()));
	rolePtr->SetOwnerTenantId(tenantId);
	rolePtr->SetApplicability(applicability);
	rolePtr->SetPairedRoleId(input.pairedRoleId.value_or(QByteArray()));

	QByteArrayList grantedRoleIds;
	for (const QByteArray& grantedRoleId : imtsdl::FromElementList(input.grantedRoleIds)){
		if (!grantedRoleId.isEmpty() && !grantedRoleIds.contains(grantedRoleId)){
			grantedRoleIds.append(grantedRoleId);
		}
	}

	const bool isAutoGiven = input.isTemplateAutoGiven.value_or(false) && !grantedRoleIds.isEmpty();

	QByteArray roleId = rolePtr->GetRoleId();
	const bool isNew = roleId.isEmpty();

	// The template as the organization gives it now: of its own role, or its own one of a system role
	imtauth::IPartyRoleInfoUniquePtr storedTemplatePtr = isNew ? nullptr : m_roleCatalogCompPtr->GetTenantRole(tenantId, roleId);
	QByteArrayList storedGrantedRoleIds = storedTemplatePtr.IsValid() ? storedTemplatePtr->GetGrantedRoleIds() : QByteArrayList();
	const QByteArray storedProductId = storedTemplatePtr.IsValid() ? storedTemplatePtr->GetTemplateProductId() : QByteArray();
	const bool storedAutoGiven = storedTemplatePtr.IsValid() && storedTemplatePtr->IsTemplateAutoGiven();

	QByteArrayList sortedGrantedRoleIds = grantedRoleIds;
	std::sort(sortedGrantedRoleIds.begin(), sortedGrantedRoleIds.end());
	std::sort(storedGrantedRoleIds.begin(), storedGrantedRoleIds.end());
	const bool areGrantedRolesChanged = sortedGrantedRoleIds != storedGrantedRoleIds;

	// The template is given in the contracts of a product: the one named, else the stored one unless the roles change,
	// else the one of the request
	QByteArray templateProductId = input.templateProductId.value_or(QByteArray());
	if (templateProductId.isEmpty()){
		templateProductId = (!areGrantedRolesChanged && !storedProductId.isEmpty()) ? storedProductId : imtgql::GetRequestProductId(gqlRequest);
	}

	// A changed template changes the permissions given in the contracts: it is giving them
	const bool isTemplateChanged = areGrantedRolesChanged || isAutoGiven != storedAutoGiven
				|| (templateProductId != storedProductId && !(grantedRoleIds.isEmpty() && storedGrantedRoleIds.isEmpty()));
	if (isTemplateChanged
				&& !HasTenantManageAccess(*m_tenantManagerCompPtr, m_membershipManagerCompPtr.GetPtr(), gqlRequest, tenantId, {s_giveContractPermissionsPermission}, error)){
		response.errorMessage = QStringLiteral("The roles a role gives are changed by the ones who give the permissions in the contracts");

		return response;
	}

	// The template gives roles of the organization in its product only
	if (isTemplateChanged && !grantedRoleIds.isEmpty()){
		imtauth::ContractGrantableRoles grantableRoles;
		if (!m_contractManagerCompPtr.IsValid()
					|| !m_contractManagerCompPtr->GetGrantableRoles(CreateActor(gqlRequest, tenantId, templateProductId), grantableRoles, error, &grantedRoleIds)){
			response.errorMessage = error.isEmpty()
						? QStringLiteral("The roles of the organization are not available")
						: TranslateContractManagerMessage(m_translationManagerCompPtr.GetPtr(), gqlRequest, error);

			return response;
		}

		QSet<QByteArray> grantableRoleIds;
		for (const imtauth::ContractGrantableRole& grantableRole : std::as_const(grantableRoles)){
			grantableRoleIds.insert(grantableRole.roleId);
		}

		for (const QByteArray& grantedRoleId : std::as_const(grantedRoleIds)){
			if (!grantableRoleIds.contains(grantedRoleId)){
				response.errorMessage = QStringLiteral("The role '%1' is not a role of your organization in the product").arg(QString::fromUtf8(grantedRoleId));

				return response;
			}
		}
	}

	rolePtr->SetTemplateProductId(templateProductId);
	rolePtr->SetGrantedRoleIds(grantedRoleIds);
	rolePtr->SetTemplateAutoGiven(isAutoGiven);

	// A system role is the same for every organization: each one sets only its own template of it
	imtauth::IPartyRoleInfoUniquePtr storedRolePtr = isNew ? nullptr : m_roleCatalogCompPtr->GetRole(roleId);
	const bool isSystemRole = storedRolePtr.IsValid() && storedRolePtr->GetOwnerTenantId().isEmpty();
	if (isNew){
		roleId = m_roleCatalogCompPtr->CreateRole(*rolePtr, error);
	}
	else if (isSystemRole){
		if (!m_roleCatalogCompPtr->SetRoleTemplate(tenantId, roleId, templateProductId, grantedRoleIds, isAutoGiven, error)){
			roleId.clear();
		}
	}
	else if (!m_roleCatalogCompPtr->UpdateRole(*rolePtr, error)){
		roleId.clear();
	}

	if (roleId.isEmpty()){
		response.errorMessage = error;

		return response;
	}

	response.success = true;
	response.itemId = roleId;
	response.changedAllocationCount = 0;

	// The permissions given by the template follow it; a new role gave nothing yet
	if (!isNew && isTemplateChanged && m_contractManagerCompPtr.IsValid()){
		int changedCount = 0;
		QList<QString> failedMessages;
		ApplyTemplate(CreateActor(gqlRequest, tenantId, templateProductId), roleId, changedCount, failedMessages);

		// The template left its product: what it gave there is taken back
		if (!storedProductId.isEmpty() && storedProductId != templateProductId){
			ApplyTemplate(CreateActor(gqlRequest, tenantId, storedProductId), roleId, changedCount, failedMessages);
		}

		response.changedAllocationCount = changedCount;
		response.failedAllocationMessages = imtsdl::ToElementList(failedMessages);
	}

	return response;
}


sdlauth::CCatalogCommandPayload CContractCatalogControllerComp::OnSetPartyRoleArchived(
			const sdlauth::CSetPartyRoleArchivedGqlRequest& setPartyRoleArchivedRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	sdlauth::CCatalogCommandPayload response;
	response.success = false;

	const sdlauth::SetPartyRoleArchivedRequestArguments arguments = setPartyRoleArchivedRequest.GetRequestedArguments();
	const sdlauth::CSetCatalogItemArchivedInput input = arguments.input ? *arguments.input : sdlauth::CSetCatalogItemArchivedInput();
	const QByteArray tenantId = input.tenantId.value_or(QByteArray());
	const QByteArray roleId = input.itemId.value_or(QByteArray());

	QString error;
	if (!HasTenantManageAccess(*m_tenantManagerCompPtr, m_membershipManagerCompPtr.GetPtr(), gqlRequest, tenantId, {s_editPartyRolesPermission}, error)
				|| !m_roleCatalogCompPtr->SetRoleArchived(tenantId, roleId, input.isArchived.value_or(true), error)){
		response.errorMessage = error;

		return response;
	}

	response.success = true;
	response.itemId = roleId;

	return response;
}


sdlauth::CCatalogCommandPayload CContractCatalogControllerComp::OnSaveContractType(
			const sdlauth::CSaveContractTypeGqlRequest& saveContractTypeRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	sdlauth::CCatalogCommandPayload response;
	response.success = false;

	const sdlauth::SaveContractTypeRequestArguments arguments = saveContractTypeRequest.GetRequestedArguments();
	const QByteArray tenantId = arguments.input ? arguments.input->tenantId.value_or(QByteArray()) : QByteArray();

	QString error;
	if (!HasTenantManageAccess(*m_tenantManagerCompPtr, m_membershipManagerCompPtr.GetPtr(), gqlRequest, tenantId, {s_editContractTypesPermission}, error)){
		response.errorMessage = error;

		return response;
	}

	imtauth::IContractTypeInfoUniquePtr typePtr = m_typeFactoryCompPtr.CreateInstance();
	if (!typePtr.IsValid() || !arguments.input->contractType){
		response.errorMessage = QStringLiteral("The type of contracts is missing");

		return response;
	}

	const sdlauth::CContractTypeInput& input = *arguments.input->contractType;
	typePtr->SetTypeId(input.typeId.value_or(QByteArray()));
	typePtr->SetName(input.name.value_or(QString()));
	typePtr->SetDescription(input.description.value_or(QString()));
	typePtr->SetOwnerTenantId(tenantId);
	typePtr->SetNumberPrefix(input.numberPrefix.value_or(QString()));
	typePtr->SetLinkScheme(input.linkScheme ? imtsdl::ConvertEnum<imtauth::IContractTypeInfo::LinkScheme>(*input.linkScheme) : imtauth::IContractTypeInfo::LS_MANUAL);
	typePtr->SetStarRoleId(input.starRoleId.value_or(QByteArray()));
	typePtr->SetTermDays(input.termDays.value_or(0));
	typePtr->SetAutoRenew(input.autoRenew.value_or(false));
	typePtr->SetRenewalPeriodDays(input.renewalPeriodDays.value_or(0));
	typePtr->SetRenewalNoticeDays(input.renewalNoticeDays.value_or(0));
	typePtr->SetTerminationNoticeDays(input.terminationNoticeDays.value_or(0));

	imtauth::IContractInfo::RoleSlots roleSlots;
	if (input.roleSlots){
		for (const istd::TNullableValue<sdlauth::CContractTypeRoleSlotInput>& item : *input.roleSlots){
			if (item){
				imtauth::IContractInfo::RoleSlot slot;
				slot.roleId = item->roleId.value_or(QByteArray());
				slot.minCount = item->minCount.value_or(0);
				slot.maxCount = item->maxCount.value_or(0);
				roleSlots.append(slot);
			}
		}
	}

	typePtr->SetRoleSlots(roleSlots);

	imtauth::IContractTypeInfo::AllocationTemplates allocationTemplates;
	if (input.allocationTemplates){
		for (const istd::TNullableValue<sdlauth::CContractAllocationTemplateInput>& item : *input.allocationTemplates){
			if (item){
				imtauth::IContractTypeInfo::AllocationTemplate allocationTemplate;
				allocationTemplate.grantorRoleId = item->grantorRoleId.value_or(QByteArray());
				allocationTemplate.granteeRoleId = item->granteeRoleId.value_or(QByteArray());
				allocationTemplate.productId = item->productId.value_or(QByteArray());
				allocationTemplate.permissionIds = imtsdl::FromElementList(item->permissionIds);
				allocationTemplates.append(allocationTemplate);
			}
		}
	}

	typePtr->SetAllocationTemplates(allocationTemplates);

	QByteArray typeId = typePtr->GetTypeId();

	// A system type is the same for every organization: each one sets only its own roles of the parties for it
	imtauth::IContractTypeInfoUniquePtr storedTypePtr = typeId.isEmpty() ? nullptr : m_typeCatalogCompPtr->GetType(typeId);
	if (storedTypePtr.IsValid() && storedTypePtr->GetOwnerTenantId().isEmpty()){
		const bool isSet = input.resetRoles.value_or(false)
					? m_typeCatalogCompPtr->ResetTypeRoles(tenantId, typeId, error)
					: m_typeCatalogCompPtr->SetTypeRoles(tenantId, typeId, roleSlots, typePtr->GetStarRoleId(), error);
		if (!isSet){
			response.errorMessage = error;

			return response;
		}

		response.success = true;
		response.itemId = typeId;

		return response;
	}

	if (typeId.isEmpty()){
		typeId = m_typeCatalogCompPtr->CreateType(*typePtr, error);
	}
	else if (!m_typeCatalogCompPtr->UpdateType(*typePtr, error)){
		typeId.clear();
	}

	if (typeId.isEmpty()){
		response.errorMessage = error;

		return response;
	}

	response.success = true;
	response.itemId = typeId;

	return response;
}


sdlauth::CCatalogCommandPayload CContractCatalogControllerComp::OnSetContractTypeArchived(
			const sdlauth::CSetContractTypeArchivedGqlRequest& setContractTypeArchivedRequest,
			const ::imtgql::CGqlRequest& gqlRequest,
			QString& /*errorMessage*/) const
{
	sdlauth::CCatalogCommandPayload response;
	response.success = false;

	const sdlauth::SetContractTypeArchivedRequestArguments arguments = setContractTypeArchivedRequest.GetRequestedArguments();
	const sdlauth::CSetCatalogItemArchivedInput input = arguments.input ? *arguments.input : sdlauth::CSetCatalogItemArchivedInput();
	const QByteArray tenantId = input.tenantId.value_or(QByteArray());
	const QByteArray typeId = input.itemId.value_or(QByteArray());

	QString error;
	if (!HasTenantManageAccess(*m_tenantManagerCompPtr, m_membershipManagerCompPtr.GetPtr(), gqlRequest, tenantId, {s_editContractTypesPermission}, error)
				|| !m_typeCatalogCompPtr->SetTypeArchived(tenantId, typeId, input.isArchived.value_or(true), error)){
		response.errorMessage = error;

		return response;
	}

	response.success = true;
	response.itemId = typeId;

	return response;
}


// private methods

imtauth::ContractActor CContractCatalogControllerComp::CreateActor(const ::imtgql::CGqlRequest& gqlRequest, const QByteArray& tenantId, const QByteArray& productId) const
{
	const imtgql::IGqlContext* contextPtr = gqlRequest.GetRequestContext();
	const imtauth::IUserInfo* userInfoPtr = (contextPtr != nullptr) ? contextPtr->GetUserInfo() : nullptr;

	imtauth::ContractActor retVal;
	retVal.tenantId = tenantId;
	retVal.userId = (contextPtr != nullptr) ? contextPtr->GetUserId() : QByteArray();
	retVal.userName = (userInfoPtr != nullptr) ? userInfoPtr->GetName() : QString();
	retVal.productId = productId;

	return retVal;
}


void CContractCatalogControllerComp::ApplyTemplate(const imtauth::ContractActor& actor, const QByteArray& roleId, int& changedCount, QList<QString>& failedMessages) const
{
	imtauth::ContractAllocationResults results;
	QString error;
	if (!m_contractManagerCompPtr->ApplyRoleTemplate(actor, roleId, results, error)){
		failedMessages.append(error);

		return;
	}

	for (const imtauth::ContractAllocationResult& result : std::as_const(results)){
		if (result.status == imtauth::ContractAllocationResult::RS_DONE){
			++changedCount;
		}
		else if (result.status == imtauth::ContractAllocationResult::RS_FAILED){
			imtauth::IContractInfoUniquePtr contractPtr = m_contractManagerCompPtr->GetContract(result.contractId);
			const QString contractTitle = contractPtr.IsValid() ? contractPtr->GetNumber() : QString::fromUtf8(result.contractId);
			failedMessages.append(QStringLiteral("%1: %2").arg(contractTitle, result.errorMessage));
		}
	}
}


} // namespace imtauthgql


