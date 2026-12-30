// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// ImtCore includes
#include <imtauth/CTenantFilterParam.h>
#include <imtauth/CUserInfo.h>
#include <imtauth/ITenantConnectionRequestManager.h>
#include <imtauth/ITenantEntityBindingManager.h>
#include <imtauth/IDelegatedAccess.h>
#include <imtauth/ITenantMembershipManager.h>
#include <imtauth/IRoleInfoProvider.h>
#include <istd/IChangeable.h>
#include <imtlic/IProductInfo.h>
#include <imtlic/CFeatureInfo.h>
#include <imtsdl/TElementList.h>
#include <iqt/ITranslationManager.h>
#include <iqt/iqt.h>
#include <imtgql/CGqlRequest.h>
#include <imtgql/imtgql.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/Tenants.h>
#include <GeneratedFiles/imtauthsdl/SDL/1.0/CPP/Permissions.h>
#include <imtauthgql/CAssignmentCollector.h>
#include <imtauthgql/TenantAccess.h>
#include <imtservergql/imtservergql.h>
#include <imtservergql/CAuthorizationSnapshot.h>


// Qt includes
#include <QtCore/QSet>
#include <QtCore/QByteArrayList>
#include <imtauth/IUserInfo.h>
#include <imtauth/IUserGroupInfoProvider.h>
#include <imtauth/imtauth.h>


/**
	\namespace imtauthgql
	\brief Authentication GraphQL API Layer Module

	The \b imtauthgql module provides GraphQL API endpoints for authentication and
	authorization services, enabling remote user management, role administration,
	permission checking, and session handling through GraphQL queries and mutations.
*/

namespace imtauthgql
{


/**
	Collect flat permission entries from a feature subtree.
	A permission is identified by the full path of its feature, e.g. "/Administration/EditUser/AddUser".
	When allowedPermissionsPtr is set, returns only entries reachable from selected nodes.
	When requirementsPtr is set, each entry lists the permissions it requires.
*/
template<typename TEntry>
inline bool CollectPermissionEntries(
			const imtlic::CFeatureInfo& featureInfo,
			imtsdl::TElementList<TEntry>& entries,
			const QByteArray& languageId,
			const QSet<QByteArray>* allowedPermissionsPtr,
			const QString& parentName,
			const iqt::ITranslationManager* translationManagerPtr,
			bool parentSelected = false,
			bool usePath = true,
			const imtlic::PermissionRequirements* requirementsPtr = nullptr)
{
	if (!featureInfo.IsPermission()){
		return false;
	}

	const imtlic::IFeatureInfo::FeatureInfoList& subFeatures = featureInfo.GetSubFeatures();

	QString featureName = featureInfo.GetFeatureName();
	if (translationManagerPtr != nullptr){
		featureName = iqt::GetTranslation(translationManagerPtr, featureName.toUtf8(), languageId, QByteArrayLiteral("Feature"));
	}

	QString displayName = parentName.isEmpty() ? featureName : (parentName + QStringLiteral(" / ") + featureName);
	QByteArray currentPath = imtlic::CalculateFeaturePath(featureInfo);

	if (subFeatures.isEmpty()){
		// Held permissions may still be stored by feature id alone, so what the
		// user holds is matched against the tree by the common rule.
		if (allowedPermissionsPtr != nullptr && !parentSelected && !imtauth::HasPermission(*allowedPermissionsPtr, currentPath)){
			return false;
		}

		QString featureDescription = featureInfo.GetFeatureDescription();
		if (translationManagerPtr != nullptr){
			featureDescription = iqt::GetTranslation(translationManagerPtr, featureDescription.toUtf8(), languageId, QByteArrayLiteral("Feature"));
		}

		TEntry entry;
		entry.permissionId = usePath ? currentPath : featureInfo.GetFeatureId();
		entry.displayName = displayName;
		entry.description = featureDescription;
		if (requirementsPtr != nullptr && usePath){
			entry.requirements.Emplace().FromList(requirementsPtr->value(currentPath));
		}
		entries.append(entry);

		return true;
	}

	imtsdl::TElementList<TEntry> childEntries;
	int childCount = 0;
	const bool thisNodeSelected = parentSelected
				|| (allowedPermissionsPtr != nullptr && imtauth::HasPermission(*allowedPermissionsPtr, currentPath, false));

	for (int i = 0; i < subFeatures.count(); i++){
		const imtlic::IFeatureInfo::FeatureInfoPtr& subFeaturePtr = subFeatures.at(i);
		if (!subFeaturePtr.IsValid()){
			continue;
		}

		const imtlic::CFeatureInfo* subFeatureInfoPtr = dynamic_cast<const imtlic::CFeatureInfo*>(subFeaturePtr.GetPtr());
		if (subFeatureInfoPtr == nullptr){
			continue;
		}

		if (CollectPermissionEntries<TEntry>(
					*subFeatureInfoPtr,
					childEntries,
					languageId,
					allowedPermissionsPtr,
					displayName,
					translationManagerPtr,
					thisNodeSelected,
					usePath,
					requirementsPtr)){
			childCount++;
		}
	}

	if (allowedPermissionsPtr != nullptr && childCount == 0){
		return false;
	}

	for (const TEntry& childEntry : childEntries.ToList()){
		entries.append(childEntry);
	}

	return childCount > 0;
}


/**
	Build top-level permission groups with flattened path-based entries.
	When allowedPermissionsPtr is set, only selected group subtrees are included.
*/
template<typename TGroup, typename TEntry>
inline void BuildPermissionGroups(
			imtlic::IProductInfo* productInfoPtr,
			const iqt::ITranslationManager* translationManagerPtr,
			imtsdl::TElementList<TGroup>& groups,
			const QByteArray& languageId,
			const QSet<QByteArray>* allowedPermissionsPtr)
{
	if (productInfoPtr == nullptr){
		return;
	}

	imtbase::IObjectCollection* featureCollectionPtr = productInfoPtr->GetFeatures();
	if (featureCollectionPtr == nullptr){
		return;
	}

	const imtlic::PermissionRequirements requirements = imtlic::CollectPermissionRequirements(*productInfoPtr);

	imtbase::ICollectionInfo::Ids elementIds = featureCollectionPtr->GetElementIds();
	for (imtbase::ICollectionInfo::Id& elementId : elementIds){
		imtbase::IObjectCollection::DataPtr dataPtr;
		if (!featureCollectionPtr->GetObjectData(elementId, dataPtr)){
			continue;
		}

		const imtlic::CFeatureInfo* featureInfoPtr = dynamic_cast<const imtlic::CFeatureInfo*>(dataPtr.GetPtr());
		if (featureInfoPtr == nullptr || !featureInfoPtr->IsPermission()){
			continue;
		}

		QByteArray groupId = featureInfoPtr->GetFeatureId();
		QString groupName = featureInfoPtr->GetFeatureName();
		if (translationManagerPtr != nullptr){
			groupName = iqt::GetTranslation(translationManagerPtr, groupName.toUtf8(), languageId, QByteArrayLiteral("Feature"));
		}

		TGroup group;
		group.groupId = groupId;
		group.groupName = groupName;
		group.entries.Emplace();

		const imtlic::IFeatureInfo::FeatureInfoList& subFeatures = featureInfoPtr->GetSubFeatures();
		bool hasEntries = false;
		const bool groupSelected = (allowedPermissionsPtr != nullptr
					&& imtauth::HasPermission(*allowedPermissionsPtr, imtlic::CalculateFeaturePath(*featureInfoPtr), false));

		if (subFeatures.isEmpty()){
			hasEntries = CollectPermissionEntries<TEntry>(
					*featureInfoPtr,
					*group.entries,
					languageId,
					allowedPermissionsPtr,
					QString(),
					translationManagerPtr,
					groupSelected,
					true,
					&requirements);
		}
		else{
			for (int i = 0; i < subFeatures.count(); i++){
				const imtlic::IFeatureInfo::FeatureInfoPtr& subFeaturePtr = subFeatures.at(i);
				if (!subFeaturePtr.IsValid()){
					continue;
				}

				const imtlic::CFeatureInfo* subFeatureInfoPtr = dynamic_cast<const imtlic::CFeatureInfo*>(subFeaturePtr.GetPtr());
				if (subFeatureInfoPtr != nullptr){
					if (CollectPermissionEntries<TEntry>(
							*subFeatureInfoPtr,
							*group.entries,
							languageId,
							allowedPermissionsPtr,
							QString(),
							translationManagerPtr,
							groupSelected,
							true,
							&requirements)){
						hasEntries = true;
					}
				}
			}
		}

		if (allowedPermissionsPtr != nullptr && !hasEntries){
			continue;
		}

		groups.append(group);
	}
}


/**
	Build permission groups from an IFeatureInfoProvider (used for organization-specific permissions).
	Follows the same flattening logic as BuildPermissionGroups.
*/
template<typename TGroup, typename TEntry>
inline void BuildPermissionGroupsFromProvider(
			const imtlic::IFeatureInfoProvider* providerPtr,
			const iqt::ITranslationManager* translationManagerPtr,
			imtsdl::TElementList<TGroup>& groups,
			const QByteArray& languageId,
			const QSet<QByteArray>* allowedPermissionsPtr)
{
	if (providerPtr == nullptr){
		return;
	}

	const imtbase::ICollectionInfo& coll = providerPtr->GetFeatureList();
	imtbase::ICollectionInfo::Ids elementIds = coll.GetElementIds();
	for (const auto& elementId : elementIds){
		imtlic::IFeatureInfoSharedPtr featPtr = providerPtr->GetFeatureInfo(elementId);
		if (!featPtr.IsValid()) continue;

		const imtlic::CFeatureInfo* featureInfoPtr = dynamic_cast<const imtlic::CFeatureInfo*>(featPtr.GetPtr());
		if (featureInfoPtr == nullptr || !featureInfoPtr->IsPermission()){
			continue;
		}

		QByteArray groupId = featureInfoPtr->GetFeatureId();
		QString groupName = featureInfoPtr->GetFeatureName();
		if (translationManagerPtr != nullptr){
			groupName = iqt::GetTranslation(translationManagerPtr, groupName.toUtf8(), languageId, QByteArrayLiteral("Feature"));
		}

		TGroup group;
		group.groupId = groupId;
		group.groupName = groupName;
		group.entries.Emplace();

		const imtlic::IFeatureInfo::FeatureInfoList& subFeatures = featureInfoPtr->GetSubFeatures();
		bool hasEntries = false;
		const bool groupSelected = (allowedPermissionsPtr != nullptr
					&& imtauth::HasPermission(*allowedPermissionsPtr, imtlic::CalculateFeaturePath(*featureInfoPtr), false));

		if (subFeatures.isEmpty()){
			hasEntries = CollectPermissionEntries<TEntry>(
					*featureInfoPtr,
					*group.entries,
					languageId,
					allowedPermissionsPtr,
					QString(),
					translationManagerPtr,
					groupSelected);
		}
		else{
			for (int i = 0; i < subFeatures.count(); i++){
				const imtlic::IFeatureInfo::FeatureInfoPtr& subFeaturePtr = subFeatures.at(i);
				if (!subFeaturePtr.IsValid()) continue;
				const imtlic::CFeatureInfo* subFeatureInfoPtr = dynamic_cast<const imtlic::CFeatureInfo*>(subFeaturePtr.GetPtr());
				if (subFeatureInfoPtr != nullptr){
					if (CollectPermissionEntries<TEntry>(
							*subFeatureInfoPtr,
							*group.entries,
							languageId,
							allowedPermissionsPtr,
							QString(),
							translationManagerPtr,
							groupSelected)){
						hasEntries = true;
					}
				}
			}
		}

		if (allowedPermissionsPtr != nullptr && !hasEntries){
			continue;
		}

		groups.append(group);
	}
}


/**
	Add to held permissions what they imply through the feature requirements of the product,
	with the paths each one is required through, and give them the display names of the product.
	\param availablePermissions Permissions the organization may hold; empty sets no limit.
*/
inline void AddRequiredPermissions(
			imtsdl::TElementList<sdl::V1_0::imtauth::CAssignment>& permissions,
			imtlic::IProductInfo& productInfo,
			const iqt::ITranslationManager* translationManagerPtr,
			const QByteArray& languageId,
			const QByteArrayList& availablePermissions)
{
	imtsdl::TElementList<sdl::V1_0::imtauth::CPermissionGroup> groups;
	BuildPermissionGroups<sdl::V1_0::imtauth::CPermissionGroup, sdl::V1_0::imtauth::CPermissionEntry>(
				&productInfo,
				translationManagerPtr,
				groups,
				languageId,
				nullptr);

	QHash<QByteArray, QString> names;
	imtlic::PermissionRequirements requirements;
	for (const istd::TNullableValue<sdl::V1_0::imtauth::CPermissionGroup>& group : groups){
		if (!group.HasValue() || !group->entries){
			continue;
		}

		const QString groupName = group->groupName ? *group->groupName : QString();
		for (const istd::TNullableValue<sdl::V1_0::imtauth::CPermissionEntry>& entry : *group->entries){
			if (!entry.HasValue() || !entry->permissionId){
				continue;
			}

			// A feature without sub-features is a group of its own and carries the group's name.
			const QString displayName = entry->displayName ? *entry->displayName : QString();
			names.insert(*entry->permissionId, (displayName == groupName) ? displayName : groupName + QStringLiteral(" / ") + displayName);

			if (entry->requirements){
				requirements.insert(*entry->permissionId, entry->requirements->ToList());
			}
		}
	}

	CAssignmentCollector::AddRequiredPermissions(permissions, requirements, names, availablePermissions);
}


/**
	Create an optional tenant filter param from a tenant id.
	Empty tenant id is allowed and represents NoOrganization context.
	The returned pointer is owned by the caller (ParamsSet takes ownership via SetEditableParameter).
*/
inline imtauth::CTenantFilterParam* CreateTenantFilterParam(const QByteArray& tenantId)
{
	imtauth::CTenantFilterParam* tenantFilterPtr = new imtauth::CTenantFilterParam();
	tenantFilterPtr->SetTenantId(tenantId);

	return tenantFilterPtr;
}


/**
	Create an optional tenant filter param from the GQL request context.
	Returns nullptr when no request context is available.
	The filter selects the data of the tenant of the context (\see imtgql::GetDataTenantId):
	the organization of the session, otherwise the personal space of the user.
	The superuser outside of organizations selects every personal space: a user filter without a user ID.
	A context without a tenant gives an empty-tenant filter (no-organization isolation, NOT EXISTS binding).
	The returned pointer is owned by the caller (ParamsSet takes ownership via SetEditableParameter).
*/
inline imtauth::CTenantFilterParam* CreateTenantFilterParam(const imtgql::CGqlRequest& gqlRequest)
{
	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	if (gqlContextPtr == nullptr){
		return nullptr;
	}

	const imtauth::IUserInfo* userInfoPtr = gqlContextPtr->GetUserInfo();
	const bool isSuperuser = userInfoPtr != nullptr && userInfoPtr->IsAdmin();

	imtbase::TenantType tenantType = imtbase::TT_ORGANIZATION;
	QByteArray tenantId = imtgql::GetDataTenantId(*gqlContextPtr, tenantType);
	if (isSuperuser && tenantType == imtbase::TT_USER){
		tenantId.clear();
	}

	imtauth::CTenantFilterParam* tenantFilterPtr = new imtauth::CTenantFilterParam();
	tenantFilterPtr->SetTenantId(tenantId);
	tenantFilterPtr->SetTenantType(tenantType);

	// Owner and superuser see every document shared with the organization, regardless of its distribution
	const bool isPrivilegedUser = gqlContextPtr->IsTenantOwner() || isSuperuser;
	tenantFilterPtr->SetUserGroupIds(userInfoPtr != nullptr ? userInfoPtr->GetGroups() : QByteArrayList(), !isPrivilegedUser);

	// Only the superuser changes the system documents, in any space; a personal token of the superuser only reads them
	if (isSuperuser && !gqlContextPtr->HasPermissionBoundary()){
		tenantFilterPtr->SetSystemDocumentsAccessLevel(imtauth::IDocumentShareInfo::DAL_OWNER);
	}

	// The members distributing the received documents see the ones not given to any group yet: a permission of the membership, not of a role
	if (!isPrivilegedUser && tenantType == imtbase::TT_ORGANIZATION && !tenantId.isEmpty()){
		tenantFilterPtr->SetShareDistributor(imtauth::HasPermission(gqlContextPtr->GetOrganizationPermissions(), s_distributeContractPermissionsPermission));
	}

	return tenantFilterPtr;
}

/**
	Check whether a request was issued by the superuser.

	Only the superuser may change the account state (imtauth::IUserInfo::IsEnabled),
	so every write path accepting the 'enabled' field guards it with this check and ignores
	the field for anyone else.
	A request without a resolved user info is never treated as superuser.
*/
inline bool IsSuperuserRequest(const imtgql::CGqlRequest& gqlRequest)
{
	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	if (gqlContextPtr == nullptr){
		return false;
	}

	const imtauth::IUserInfo* contextUserInfoPtr = gqlContextPtr->GetUserInfo();

	return (contextUserInfoPtr != nullptr) && contextUserInfoPtr->IsAdmin();
}


/**
	The superuser in a session of its own: a personal token of the superuser must not manage the identities of servers.
	A superuser coming through the server of a product is no superuser here.
*/
inline bool IsSuperuserSessionRequest(const imtgql::CGqlRequest& gqlRequest)
{
	return IsSuperuserRequest(gqlRequest) && !gqlRequest.GetRequestContext()->GetToken().startsWith(QByteArrayLiteral("imt_pat_"));
}


/**
	The request is authenticated with a session token of its own user, not with a personal access token, the token of a
	server or an OAuth access token. Only such a request may open a session or switch its organization: a new session
	has no permission boundary, so a bounded token opening one would leave its boundary behind.
	The claims are read without the signature: the token was checked when the context was created.
*/
inline bool IsSessionTokenRequest(const imtgql::CGqlRequest& gqlRequest)
{
	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();
	if (gqlContextPtr == nullptr){
		return false;
	}

	imtauth::SessionTokenClaims claims;
	if (!imtauth::ParseSessionTokenClaims(gqlContextPtr->GetToken(), claims)){
		return false;
	}

	return !claims.userId.isEmpty() && !claims.sessionId.isEmpty() && claims.userId == gqlContextPtr->GetUserId();
}


/**
	The product whose server sent the request, empty for a request made at this server directly.
	A session opened or refreshed by the request belongs to it.
*/
inline QByteArray GetRequestServerProductId(const imtgql::CGqlRequest& gqlRequest)
{
	const imtgql::IGqlContext* gqlContextPtr = gqlRequest.GetRequestContext();

	return gqlContextPtr != nullptr ? gqlContextPtr->GetServerProductId() : QByteArray();
}


/**
	A message of the contract manager in the language of the caller. A message without a translation, and any message for a
	caller without a language, stays English.
*/
inline QString TranslateContractManagerMessage(
			const iqt::ITranslationManager* translationManagerPtr,
			const imtgql::CGqlRequest& gqlRequest,
			const QString& message)
{
	const QByteArray languageId = imtgql::GetRequestLanguageId(gqlRequest);
	if (languageId.isEmpty()){
		return message;
	}

	return iqt::GetTranslation(translationManagerPtr, message.toUtf8(), languageId, QByteArrayLiteral("CContractManagerComp"));
}


/**
	Remove the password hash and the hashes of the earlier passwords from a user copy that leaves the server.
*/
/**
	The visual status of a document of a collection: the translated name of the collection, then the name of the document.
	\param context	Translation context of the collection name, the class that marks it with QT_TR_NOOP.
*/
inline QString CreateVisualStatusText(
			const iqt::ITranslationManager* translationManagerPtr,
			const imtgql::IGqlContext* gqlContextPtr,
			const char* collectionName,
			const QByteArray& context,
			const QString& documentName)
{
	const QByteArray languageId = (gqlContextPtr != nullptr) ? gqlContextPtr->GetLanguageId() : QByteArray();
	const QString translation = iqt::GetTranslation(translationManagerPtr, QByteArray(collectionName), languageId, context);

	return translation + QStringLiteral(" / ") + (documentName.isEmpty() ? QStringLiteral("<no name>") : documentName);
}


inline void RemovePasswordData(imtauth::IUserInfo& userInfo)
{
	userInfo.SetPasswordHash(QByteArray());
	userInfo.SetPasswordHistory(QByteArrayList());
}


/**
	Adapts (filters) the roles, groups and permissions of a user according to the
	current tenant context, and enriches with the permissions delegated by contracts.

	This is the shared logic for tenant-aware UserInfo transformation.

	- For empty tenantId (No Organization): keeps only entities that have no
	  tenant bindings at all (global items).
	- For non-empty tenantId: keeps only entities explicitly bound to that tenant.
	- Additionally adds the permissions the organizations of the user receive in
	  the tenant by the allocations of their contracts.

	The function returns a (possibly cloned) adapted object, or the original
	base adapted if no changes were needed.

	Callers must pass the required manager pointers (can be null for optional
	behavior).
*/

/**
 * Helper function (used internally by AdaptUserForTenant) to determine
 * whether a given role, group or permission entity should be visible
 * for the supplied tenant context.
 *
 * - If tenantId is empty (No Organization): only entities that have
 *   absolutely no tenant bindings are kept (i.e. true global items).
 * - If tenantId is non-empty: only entities that have an explicit
 *   binding to that tenant are kept.
 * \param isCompletePtr [optional] Cleared when the bindings could not be read, so the answer says nothing; never set.
 */
inline bool ShouldKeepEntityForTenant(
				imtauth::ITenantEntityBindingManager* bindingManager,
				const QByteArray& tenantId,
				const QByteArray& entityType,
				const QByteArray& entityId,
				bool* isCompletePtr = nullptr)
{
	if (bindingManager == nullptr || entityId.isEmpty()){
		return true;
	}

	bool isRead = true;
	const bool retVal = tenantId.isEmpty()
				? !bindingManager->HasOrganizationBinding(entityType, entityId, &isRead)
				: bindingManager->HasBinding(tenantId, entityType, entityId, &isRead);
	if (!isRead && isCompletePtr != nullptr){
		*isCompletePtr = false;
	}

	return retVal;
}


/**
	The entities ShouldKeepEntityForTenant keeps, their bindings read at once. None if they could not be read.
	\param isCompletePtr [optional] Cleared when the bindings could not be read; never set.
*/
inline QSet<QByteArray> SelectEntitiesForTenant(
				const imtauth::ITenantEntityBindingManager* bindingManager,
				const QByteArray& tenantId,
				const QByteArray& entityType,
				const QByteArrayList& entityIds,
				bool* isCompletePtr = nullptr)
{
	const QSet<QByteArray> allIds(entityIds.cbegin(), entityIds.cend());
	if (bindingManager == nullptr || allIds.isEmpty()){
		return allIds;
	}

	QSet<QByteArray> boundIds;
	if (!bindingManager->FindBoundEntityIds(tenantId, entityType, entityIds, boundIds)){
		if (isCompletePtr != nullptr){
			*isCompletePtr = false;
		}

		return QSet<QByteArray>();
	}

	return tenantId.isEmpty() ? allIds - boundIds : boundIds;
}


/**
	The roles or the groups a request in the tenant shows and edits: every one outside of organizations, those bound to
	the organization in it. The editors of an organization show only these.
*/
inline QSet<QByteArray> SelectEditableInTenant(
				const imtauth::ITenantEntityBindingManager* bindingManager,
				const QByteArray& tenantId,
				const QByteArray& entityType,
				const QByteArrayList& entityIds)
{
	return tenantId.isEmpty()
				? QSet<QByteArray>(entityIds.cbegin(), entityIds.cend())
				: SelectEntitiesForTenant(bindingManager, tenantId, entityType, entityIds);
}


/**
	Set the roles of the principal for the product as a request in the tenant gives them: the roles it does not edit there
	(\see SelectEditableInTenant) stay. Without roles the principal keeps its direct permissions of the product.
*/
inline void SetRolesInTenant(
				imtauth::IPrincipal& principal,
				const QByteArray& productId,
				const imtauth::IPrincipal::RoleIds& roleIds,
				const QByteArray& tenantId,
				imtauth::ITenantEntityBindingManager* bindingManager)
{
	const QByteArray rolesEntity = QByteArrayLiteral("Roles");
	const imtauth::IPrincipal::RoleIds currentRoleIds = principal.GetRoles(productId);

	const QSet<QByteArray> editableRoleIds = SelectEditableInTenant(bindingManager, tenantId, rolesEntity, currentRoleIds);
	imtauth::IPrincipal::RoleIds newRoleIds;
	for (const QByteArray& roleId : currentRoleIds){
		if (!roleId.isEmpty() && !editableRoleIds.contains(roleId)){
			newRoleIds.append(roleId);
		}
	}

	for (const QByteArray& roleId : roleIds){
		if (!roleId.isEmpty() && !newRoleIds.contains(roleId)){
			newRoleIds.append(roleId);
		}
	}

	if (!newRoleIds.isEmpty()){
		principal.SetRoles(productId, newRoleIds);

		return;
	}

	for (const QByteArray& roleId : currentRoleIds){
		principal.RemoveRole(productId, roleId);
	}
}


/**
	Get the roles a user holds for the product: the directly assigned ones plus
	the roles of all groups of the user, including their parent groups.
	With a tenant, roles and parent groups of the groups count only when they are
	visible in the tenant; the user's own roles and groups are expected to be
	filtered by AdaptUserForTenant already.
	\param isCompletePtr [optional] Cleared when a binding could not be read; never set.
*/
inline imtauth::IPrincipal::RoleIds GetTenantUserRoles(
				const imtauth::IUserInfo& userInfo,
				const QByteArray& tenantId,
				const QByteArray& productId,
				imtauth::ITenantEntityBindingManager* bindingManager,
				bool* isCompletePtr = nullptr)
{
	imtauth::IPrincipal::RoleIds retVal = userInfo.GetRoles(productId);

	const imtauth::IUserGroupInfoProvider* groupProviderPtr = userInfo.GetUserGroupProvider();
	if (groupProviderPtr == nullptr){
		return retVal;
	}

	const bool isTenantScoped = !tenantId.isEmpty() && (bindingManager != nullptr);
	const QByteArray rolesEntity = QByteArrayLiteral("Roles");
	const QByteArray groupsEntity = QByteArrayLiteral("UserGroups");

	QByteArrayList pendingGroupIds = userInfo.GetGroups();
	QSet<QByteArray> visitedGroupIds;
	while (!pendingGroupIds.isEmpty()){
		const QByteArray groupId = pendingGroupIds.takeFirst();
		if (visitedGroupIds.contains(groupId)){
			continue;
		}
		visitedGroupIds.insert(groupId);

		imtauth::IUserGroupInfoSharedPtr groupPtr = groupProviderPtr->GetUserGroup(groupId);
		if (!groupPtr.IsValid()){
			continue;
		}

		for (const QByteArray& roleId : groupPtr->GetRoles(productId)){
			if (!retVal.contains(roleId) && (!isTenantScoped || ShouldKeepEntityForTenant(bindingManager, tenantId, rolesEntity, roleId, isCompletePtr))){
				retVal << roleId;
			}
		}

		for (const QByteArray& parentGroupId : groupPtr->GetParentGroups()){
			if (!isTenantScoped || ShouldKeepEntityForTenant(bindingManager, tenantId, groupsEntity, parentGroupId, isCompletePtr)){
				pendingGroupIds << parentGroupId;
			}
		}
	}

	return retVal;
}


/**
	The user as it is seen in the tenant: only its roles and groups visible there, with the permissions delegated to it
	by the contracts of its organizations as local permissions of the product.
	An invalid result means the user needs no adaptation.
	\param isCompletePtr [optional] Cleared when a binding or a contract could not be read; never set.
*/
inline istd::IChangeableUniquePtr AdaptUserForTenant(
				const QByteArray& objectId,
				const istd::IChangeable& object,
				const QByteArray& tenantId,
				const QByteArray& productId,
				imtauth::ITenantEntityBindingManager* bindingManager,
				const imtauth::IDelegatedAccess* delegatedAccess,
				bool* isCompletePtr = nullptr)
{
	// Operate on the original object for reading current assignments.
	// Explicit cast, no auto.
	const imtauth::IUserInfo* userInfoPtr = dynamic_cast<const imtauth::IUserInfo*>(&object);
	if (userInfoPtr == nullptr){
		return istd::IChangeableUniquePtr();
	}

	const QByteArray rolesEntity = QByteArrayLiteral("Roles");
	// Must match the Groups collection's SQL table name ("UserGroups"), since
	// CSqlDatabaseDocumentDelegateComp::CreateTenantBindingInsertQuery stores
	// TenantEntityBindings.EntityType as GetTableName(), not the collection ID.
	const QByteArray groupsEntity = QByteArrayLiteral("UserGroups");

	// Filter roles/groups according to tenant context.
	// empty tenantId: keep only entities with no tenant bindings at all (globals).
	// non-empty tenantId: keep only entities bound to this tenant.
	bool anyFilterChange = false;

	QByteArrayList filteredRoles;
	if (!productId.isEmpty()){
		QByteArrayList userRoles = userInfoPtr->GetRoles(productId);
		const QSet<QByteArray> keptRoles = SelectEntitiesForTenant(bindingManager, tenantId, rolesEntity, userRoles, isCompletePtr);
		for (int i = 0; i < userRoles.size(); ++i){
			const QByteArray rid = userRoles.at(i);
			if (rid.isEmpty()) continue;
			if (keptRoles.contains(rid)){
				filteredRoles.append(rid);
			} else {
				anyFilterChange = true;
			}
		}
	}

	QByteArrayList filteredGroups;
	QByteArrayList userGroups = userInfoPtr->GetGroups();
	const QSet<QByteArray> keptGroups = SelectEntitiesForTenant(bindingManager, tenantId, groupsEntity, userGroups, isCompletePtr);
	for (int i = 0; i < userGroups.size(); ++i){
		const QByteArray gid = userGroups.at(i);
		if (gid.isEmpty()) continue;
		if (keptGroups.contains(gid)){
			filteredGroups.append(gid);
		} else {
			anyFilterChange = true;
		}
	}

	// Permissions the contracts allocate to the groups of the user
	QByteArrayList delegatedPermissions;
	if (!tenantId.isEmpty() && !productId.isEmpty() && delegatedAccess != nullptr){
		bool isRead = true;
		delegatedPermissions = delegatedAccess->GetDelegatedPermissions(objectId, tenantId, productId, &isRead);
		if (!isRead && isCompletePtr != nullptr){
			*isCompletePtr = false;
		}
	}

	// Direct grants belong to the personal space. A contract is scoped to the
	// organization and must be applied after removing those grants.
	const bool hasPersonalPermissions = !tenantId.isEmpty() &&
			(productId.isEmpty() ? !userInfoPtr->GetProducts().isEmpty() : !userInfoPtr->GetLocalPermissions(productId).isEmpty());
	if (!anyFilterChange && !hasPersonalPermissions && delegatedPermissions.isEmpty()){
		return istd::IChangeableUniquePtr();
	}

	// Create a clone to modify.
	istd::IChangeableUniquePtr adaptedObjectPtr = object.CloneMe();

	imtauth::IUserInfo* adaptedUserInfoPtr = dynamic_cast<imtauth::IUserInfo*>(adaptedObjectPtr.GetPtr());
	if (adaptedUserInfoPtr == nullptr){
		if (isCompletePtr != nullptr){
			*isCompletePtr = false;
		}
		return istd::IChangeableUniquePtr();
	}

	if (anyFilterChange){
		if (!productId.isEmpty()){
			adaptedUserInfoPtr->SetRoles(productId, filteredRoles);
		}
		// reset groups to filtered list
		QByteArrayList currGroups = adaptedUserInfoPtr->GetGroups();
		for (int i = 0; i < currGroups.size(); ++i){
			const QByteArray g = currGroups.at(i);
			adaptedUserInfoPtr->RemoveFromGroup(g);
		}
		for (int i = 0; i < filteredGroups.size(); ++i){
			const QByteArray g = filteredGroups.at(i);
			adaptedUserInfoPtr->AddToGroup(g);
		}
	}

	if (!tenantId.isEmpty() && productId.isEmpty()){
		// GetPermissions({}) aggregates all products. None is scoped for this request.
		for (const QByteArray& id : userInfoPtr->GetProducts()){
			adaptedUserInfoPtr->RemoveProduct(id);
		}
	}
	else if (!tenantId.isEmpty()){
		adaptedUserInfoPtr->SetLocalPermissions(productId, delegatedPermissions);
	}

	return adaptedObjectPtr;
}


/**
	Get the permissions of a tenant-adapted user: its roles and their parent
	roles, its groups, their parent groups and the roles of those groups.
	Parent roles, parent groups and group roles count only when they are
	visible in the tenant, so an entity of another organization grants nothing.
	Without a tenant this is IPrincipal::GetPermissions().
	\param isCompletePtr [optional] Cleared when a binding could not be read; never set.
		A role or a group that could not be read is known to its provider only.
*/
inline imtauth::IPrincipal::FeatureIds GetTenantUserPermissions(
				const imtauth::IUserInfo& userInfo,
				const QByteArray& tenantId,
				const QByteArray& productId,
				imtauth::ITenantEntityBindingManager* bindingManager,
				imtauth::IRoleInfoProvider* roleInfoProvider,
				bool* isCompletePtr = nullptr)
{
	const imtauth::IRoleInfoProvider* roleProviderPtr = (roleInfoProvider != nullptr) ? roleInfoProvider : userInfo.GetRoleProvider();
	if (tenantId.isEmpty() || bindingManager == nullptr || roleProviderPtr == nullptr){
		return userInfo.GetPermissions(productId);
	}

	const QByteArray rolesEntity = QByteArrayLiteral("Roles");

	QByteArrayList pendingRoleIds = GetTenantUserRoles(userInfo, tenantId, productId, bindingManager, isCompletePtr);

	imtauth::IPrincipal::FeatureIds permissions = userInfo.GetLocalPermissions(productId);
	QSet<QByteArray> visitedRoleIds;
	while (!pendingRoleIds.isEmpty()){
		const QByteArray roleId = pendingRoleIds.takeFirst();
		if (visitedRoleIds.contains(roleId)){
			continue;
		}
		visitedRoleIds.insert(roleId);

		imtauth::IRoleUniquePtr rolePtr = roleProviderPtr->GetRole(roleId);
		if (!rolePtr.IsValid()){
			continue;
		}

		for (const QByteArray& permissionId : rolePtr->GetLocalPermissions()){
			if (!permissions.contains(permissionId)){
				permissions << permissionId;
			}
		}

		for (const QByteArray& parentRoleId : rolePtr->GetIncludedRoles()){
			if (ShouldKeepEntityForTenant(bindingManager, tenantId, rolesEntity, parentRoleId, isCompletePtr)){
				pendingRoleIds << parentRoleId;
			}
		}
	}

	return permissions;
}


/**
	Where the user and everything its permissions come from are read.
*/
struct TenantUserSources
{
	const imtbase::IObjectCollection* userCollectionPtr = nullptr;
	const imtbase::IObjectCollection* roleCollectionPtr = nullptr;
	const imtbase::IObjectCollection* groupCollectionPtr = nullptr;
	imtauth::ITenantEntityBindingManager* bindingManagerPtr = nullptr;
	const imtauth::IDelegatedAccess* delegatedAccessPtr = nullptr;
};


/**
	Compute the user for a product and an organization on what is read now.
	\param delegatedOnly A non-member must have a current contract and cannot use assignments of the target organization.
	\param userPtr	On RS_READ the user with permissions[productId] final, an empty set too, pointing to no provider.
	\return RS_FAILED when anything could not be read: no part of an incomplete computation is given.
*/
inline imtservergql::CAuthorizationSnapshot::ReadStatus ComputeTenantUser(
			const TenantUserSources& sources,
			const QByteArray& userId,
			const QByteArray& tenantId,
			const QByteArray& productId,
			istd::IChangeableUniquePtr& userPtr,
			QString& errorMessage,
			bool delegatedOnly = false)
{
	userPtr.Reset();

	imtservergql::CAuthorizationSnapshot snapshot(sources.userCollectionPtr, sources.roleCollectionPtr, sources.groupCollectionPtr);
	istd::IChangeableUniquePtr readUserPtr;
	const imtservergql::CAuthorizationSnapshot::ReadStatus status = snapshot.ReadUser(userId, readUserPtr, errorMessage);
	if (status != imtservergql::CAuthorizationSnapshot::RS_READ){
		return status;
	}

	// ReadUser returns a private copy. Remove former assignments before resolving
	// roles and groups; the contract provider reads the user's home groups itself.
	if (delegatedOnly){
		imtauth::IUserInfo& user = dynamic_cast<imtauth::IUserInfo&>(*readUserPtr);
		for (const QByteArray& id : user.GetProducts()){
			user.RemoveProduct(id);
		}
		for (const QByteArray& id : user.GetGroups()){
			user.RemoveFromGroup(id);
		}
	}

	bool isComplete = true;
	istd::IChangeableUniquePtr adaptedPtr = AdaptUserForTenant(
				userId,
				*readUserPtr,
				tenantId,
				productId,
				sources.bindingManagerPtr,
				sources.delegatedAccessPtr,
				&isComplete);
	if (!adaptedPtr.IsValid()){
		adaptedPtr = std::move(readUserPtr);
	}

	imtauth::IUserInfo* resultUserPtr = dynamic_cast<imtauth::IUserInfo*>(adaptedPtr.GetPtr());
	const imtauth::IUserInfo::FeatureIds permissions = GetTenantUserPermissions(*resultUserPtr, tenantId, productId, sources.bindingManagerPtr, &snapshot, &isComplete);
	if (!snapshot.IsComplete(errorMessage)){
		return imtservergql::CAuthorizationSnapshot::RS_FAILED;
	}
	if (!isComplete){
		errorMessage = QStringLiteral("The organization data of the user '%1' could not be read.").arg(QString::fromUtf8(userId));

		return imtservergql::CAuthorizationSnapshot::RS_FAILED;
	}

	if (delegatedOnly && permissions.isEmpty()){
		errorMessage = QStringLiteral("The organization is not open to this user.");

		return imtservergql::CAuthorizationSnapshot::RS_DENIED;
	}

	// The final set, an empty one too; the copy outlives the snapshot
	imtservergql::CAuthorizationSnapshot::DetachUser(*adaptedPtr);
	resultUserPtr->SetLocalPermissions(productId, permissions);
	userPtr = std::move(adaptedPtr);

	return imtservergql::CAuthorizationSnapshot::RS_READ;
}


/**
	Get the user as it is seen in the given tenant and product context: the result of
	AdaptUserForTenant(), or the user itself when nothing had to be adapted.
	\param adaptedPtr	keeps the adapted copy alive while the returned reference is used.
	\param isCompletePtr [optional] Cleared when a binding or a contract could not be read; never set.
*/
inline const imtauth::IUserInfo& GetTenantAdaptedUser(
				const QByteArray& userId,
				const imtauth::IUserInfo& userInfo,
				const QByteArray& tenantId,
				const QByteArray& productId,
				imtauth::ITenantEntityBindingManager* bindingManager,
				const imtauth::IDelegatedAccess* delegatedAccess,
				istd::IChangeableUniquePtr& adaptedPtr,
				bool* isCompletePtr = nullptr)
{
	adaptedPtr = AdaptUserForTenant(
				userId,
				userInfo,
				tenantId,
				productId,
				bindingManager,
				delegatedAccess,
				isCompletePtr);

	const imtauth::IUserInfo* adaptedUserPtr = dynamic_cast<const imtauth::IUserInfo*>(adaptedPtr.GetPtr());

	return (adaptedUserPtr != nullptr) ? *adaptedUserPtr : userInfo;
}


/**
	Get the effective permission set of a user for the given tenant and
	product context.

	This applies the same tenant-based adaptation as GetProfile
	(AdaptUserForTenant): only roles/groups/permissions visible in the
	current tenant - or true globals for "No Organization" - plus the permissions
	delegated by contracts are considered. Use this instead of a raw
	IPrincipal::GetPermissions() call whenever the result must reflect
	what the user actually possesses in the caller's current context (e.g.
	for building the personal-access-token scope tree or for validating
	requested token scopes).
	\param isCompletePtr [optional] Cleared when a binding or a contract could not be read, so a role may be missing or misplaced; never set.
*/
inline imtauth::IPrincipal::FeatureIds GetEffectiveUserPermissions(
				const QByteArray& userId,
				const imtauth::IUserInfo& userInfo,
				const QByteArray& tenantId,
				const QByteArray& productId,
				imtauth::ITenantEntityBindingManager* bindingManager,
				const imtauth::IDelegatedAccess* delegatedAccess,
				imtauth::IRoleInfoProvider* roleInfoProvider,
				bool* isCompletePtr = nullptr)
{
	bool isComplete = true;
	istd::IChangeableUniquePtr adaptedPtr;
	const imtauth::IUserInfo& effectiveUser = GetTenantAdaptedUser(
				userId, userInfo, tenantId, productId, bindingManager, delegatedAccess, adaptedPtr, &isComplete);
	const QByteArrayList permissions = GetTenantUserPermissions(effectiveUser, tenantId, productId, bindingManager, roleInfoProvider, &isComplete);
	if (!isComplete){
		if (isCompletePtr != nullptr){
			*isCompletePtr = false;
		}

		return {};
	}

	return permissions;
}


/**
	Get the effective roles of a user for the given tenant and product context,
	adapted the same way as GetEffectiveUserPermissions(). Contracts delegate permissions, not roles.
*/
inline imtauth::IPrincipal::RoleIds GetEffectiveUserRoles(
				const QByteArray& userId,
				const imtauth::IUserInfo& userInfo,
				const QByteArray& tenantId,
				const QByteArray& productId,
				imtauth::ITenantEntityBindingManager* bindingManager,
				const imtauth::IDelegatedAccess* delegatedAccess)
{
	istd::IChangeableUniquePtr adaptedPtr;
	const imtauth::IUserInfo& effectiveUser = GetTenantAdaptedUser(
				userId, userInfo, tenantId, productId, bindingManager, delegatedAccess, adaptedPtr);

	return GetTenantUserRoles(effectiveUser, tenantId, productId, bindingManager);
}


/**
	Restrict the effective user permissions of the context, including requirements, to a token boundary.
	A restricted superuser is an ordinary principal. Repeated restrictions intersect.
	\return false if the context has no user or the user could not be copied.
*/
inline bool RestrictUserPermissions(imtgql::IGqlContext& gqlContext, const QByteArrayList& permissions)
{
	const imtauth::IUserInfo* sourcePtr = gqlContext.GetUserInfo();
	if (sourcePtr == nullptr){
		return false;
	}

	const auto principalKind = gqlContext.GetPrincipalKind();
	QByteArrayList boundary = permissions;
	if (gqlContext.HasPermissionBoundary()){
		const QByteArrayList previous = gqlContext.GetPermissionBoundary();
		const QSet<QByteArray> previousSet(previous.cbegin(), previous.cend());
		boundary.removeIf([&previousSet](const QByteArray& permission){ return !previousSet.contains(permission); });
	}
	const QSet<QByteArray> allowed(boundary.cbegin(), boundary.cend());
	const QByteArray productId = gqlContext.GetProductId();
	QByteArrayList effective = sourcePtr->IsAdmin() ? boundary
				: sourcePtr->GetPermissions(productId) + gqlContext.GetImpliedPermissions();
	effective.removeIf([&allowed](const QByteArray& permission){ return !allowed.contains(permission); });

	imtauth::CIdentifiableUserInfo user;
	if (!user.CopyFrom(*sourcePtr)){
		return false;
	}
	for (const QByteArray& product : user.GetProducts()){
		user.SetRoles(product, imtauth::IPrincipal::RoleIds());
		user.SetLocalPermissions(product, QByteArrayList());
	}
	for (const QByteArray& group : user.GetGroups()){
		user.RemoveFromGroup(group);
	}
	user.SetLocalPermissions(productId, effective);
	gqlContext.SetUserInfo(&user);
	gqlContext.SetPrincipalKind(principalKind);
	gqlContext.SetPermissionBoundary(boundary);

	return true;
}


/**
	Check that the request may work with the data of the given product.
	A permission held in a role acts only on the objects of the product of this role; a superuser is not bound.
*/
inline bool CheckAdministeredProduct(const imtgql::IGqlContext* gqlContextPtr, const QByteArray& productId, QString& errorMessage)
{
	// Without a user the permission check of the command decides
	const imtauth::IUserInfo* userInfoPtr = gqlContextPtr != nullptr ? gqlContextPtr->GetUserInfo() : nullptr;
	if (userInfoPtr == nullptr || userInfoPtr->IsAdmin()){
		return true;
	}

	if (productId.isEmpty() || productId != gqlContextPtr->GetProductId()){
		errorMessage = QStringLiteral("The data of the product '%1' is not available in this context").arg(QString::fromUtf8(productId));

		return false;
	}

	return true;
}


/**
	Check that the roles are roles of the product they are given in: a role of another product would act in this one.
	A role that cannot be read is refused.
*/
inline bool CheckRolesOfProduct(
			const imtauth::IRoleInfoProvider* roleProviderPtr,
			const QByteArrayList& roleIds,
			const QByteArray& productId,
			QString& errorMessage)
{
	for (const QByteArray& roleId : roleIds){
		const imtauth::IRoleUniquePtr rolePtr = roleProviderPtr != nullptr ? roleProviderPtr->GetRole(roleId) : imtauth::IRoleUniquePtr();
		if (!rolePtr.IsValid()){
			errorMessage = QStringLiteral("The role '%1' is not available").arg(QString::fromUtf8(roleId));

			return false;
		}

		if (rolePtr->GetProductId() != productId){
			errorMessage = QStringLiteral("The role '%1' is a role of another product").arg(rolePtr->GetRoleName());

			return false;
		}
	}

	return true;
}


/**
	Check that each role a change gives a user or a group in a product is a role of that product.
	\param previousPtr	[optional] The stored state: the roles it held are not checked again.
*/
inline bool CheckAddedRolesOfProducts(
			const imtauth::IRoleInfoProvider* roleProviderPtr,
			const imtauth::IPrincipal* previousPtr,
			const imtauth::IPrincipal& principal,
			QString& errorMessage)
{
	for (const QByteArray& productId : principal.GetProducts()){
		const imtauth::IPrincipal::RoleIds previousRoles = previousPtr != nullptr ? previousPtr->GetRoles(productId) : imtauth::IPrincipal::RoleIds();
		imtauth::IPrincipal::RoleIds addedRoles;
		for (const QByteArray& roleId : principal.GetRoles(productId)){
			if (!previousRoles.contains(roleId)){
				addedRoles.append(roleId);
			}
		}

		if (!CheckRolesOfProduct(roleProviderPtr, addedRoles, productId, errorMessage)){
			return false;
		}
	}

	return true;
}


/**
	Check the products named in the input of an administration command: input.productId and input.item.productId.
*/
inline bool CheckAdministeredProducts(const imtgql::CGqlRequest& gqlRequest, QString& errorMessage)
{
	const imtgql::CGqlParamObject* inputPtr = gqlRequest.GetParamObject("input");
	if (inputPtr == nullptr){
		return true;
	}

	const QByteArray productId = inputPtr->GetParamArgumentValue("productId").toByteArray();
	if (!productId.isEmpty() && !CheckAdministeredProduct(gqlRequest.GetRequestContext(), productId, errorMessage)){
		return false;
	}

	const imtgql::CGqlParamObject* itemPtr = inputPtr->GetParamArgumentObjectPtr("item");
	const QByteArray itemProductId = itemPtr != nullptr ? itemPtr->GetParamArgumentValue("productId").toByteArray() : QByteArray();

	return itemProductId.isEmpty() || CheckAdministeredProduct(gqlRequest.GetRequestContext(), itemProductId, errorMessage);
}


/**
	Keep only the permissions the tokens of a request leave to its user.
	The token of a server bounds what a request through it may do here, not what its user holds in the product of that server
	(\see imtgql::IGqlContext::GetGrantingAuthority); a personal token bounds both.
*/
inline void KeepHeldPermissions(const imtgql::IGqlContext& gqlContext, QByteArrayList& permissions)
{
	bool isGrantingAdmin = false;
	QByteArrayList heldPermissions;
	const bool hasGrantingAuthority = gqlContext.GetGrantingAuthority(isGrantingAdmin, heldPermissions);
	if (hasGrantingAuthority ? isGrantingAdmin : !gqlContext.HasPermissionBoundary()){
		return;
	}

	if (!hasGrantingAuthority){
		heldPermissions = gqlContext.GetPermissionBoundary();
	}

	permissions.removeIf([&heldPermissions](const QByteArray& permission){ return !heldPermissions.contains(permission); });
}


/**
	Check that the caller holds every permission a change adds: nobody can give what he does not have himself.
	Inside an organization the permission scope of the organization limits what its roles hold.
	A request through the server of a product gives in that product what its user holds here, not only what the token of the server holds:
	the token bounds what the request may do (\see imtgql::IGqlContext::GetGrantingAuthority). The callers check the product of the data first.
	\param isUsedInOrganization	[optional] False when the permissions are given to be used outside of the organization of the
								request: its scope does not limit them there, so the caller has to hold them within that scope.
*/
inline bool CheckGrantedPermissions(
			const imtgql::IGqlContext* gqlContextPtr,
			const QByteArrayList& previousPermissions,
			const QByteArrayList& permissions,
			QString& errorMessage,
			bool isUsedInOrganization = true)
{
	bool isGrantingAdmin = false;
	QByteArrayList grantingPermissions;
	const bool hasGrantingAuthority = gqlContextPtr != nullptr && gqlContextPtr->GetGrantingAuthority(isGrantingAdmin, grantingPermissions);

	const imtauth::IUserInfo* userInfoPtr = gqlContextPtr != nullptr ? gqlContextPtr->GetUserInfo() : nullptr;
	if (hasGrantingAuthority ? isGrantingAdmin : (userInfoPtr != nullptr && userInfoPtr->IsAdmin())){
		return true;
	}

	if (isUsedInOrganization && gqlContextPtr != nullptr && !gqlContextPtr->GetTenantId().isEmpty()){
		return true;
	}

	const QByteArrayList heldPermissions = hasGrantingAuthority
				? grantingPermissions
				: (gqlContextPtr != nullptr ? imtservergql::GetUserPermissions(*gqlContextPtr) : QByteArrayList());
	for (const QByteArray& permission : permissions){
		if (!previousPermissions.contains(permission) && !imtauth::HasPermission(heldPermissions, permission)){
			errorMessage = QStringLiteral("The permission '%1' cannot be granted: you do not hold it").arg(QString::fromUtf8(permission));

			return false;
		}
	}

	return true;
}


// Entity type of the bindings that record the organization that created a user, as the users delegate writes them
static const inline QByteArray s_createdUsersEntityType = QByteArrayLiteral("CreatedUsers");


/**
	Check that a change made inside an organization gives a user no role and no group from outside of it. Such an assignment
	acts in the personal space or in another organization, where the permission scope of this one bounds nothing. What the
	user already holds stays. The administrator gives everything, and so does everyone outside of organizations.
	\param previousPtr	[optional] The stored state, null for a new user.
*/
inline bool CheckAssignmentsOfOrganization(
			const imtgql::IGqlContext* gqlContextPtr,
			const imtauth::ITenantEntityBindingManager* bindingManagerPtr,
			const imtauth::IUserInfo* previousPtr,
			const imtauth::IUserInfo& user,
			QString& errorMessage)
{
	if (gqlContextPtr == nullptr || gqlContextPtr->GetTenantId().isEmpty()){
		return true;
	}

	bool isGrantingAdmin = false;
	QByteArrayList grantingPermissions;
	const bool hasGrantingAuthority = gqlContextPtr->GetGrantingAuthority(isGrantingAdmin, grantingPermissions);
	const imtauth::IUserInfo* callerPtr = gqlContextPtr->GetUserInfo();
	if (hasGrantingAuthority ? isGrantingAdmin : (callerPtr != nullptr && callerPtr->IsAdmin())){
		return true;
	}

	const QByteArray tenantId = gqlContextPtr->GetTenantId();
	const auto areOfOrganization = [&](const QByteArray& entityType, const QByteArrayList& previousIds, const QByteArrayList& currentIds, const QString& refusal){
		const QSet<QByteArray> storedIds(previousIds.cbegin(), previousIds.cend());
		QByteArrayList addedIds;
		for (const QByteArray& id : currentIds){
			if (!storedIds.contains(id)){
				addedIds.append(id);
			}
		}

		bool isRead = true;
		const QSet<QByteArray> ownIds = SelectEntitiesForTenant(bindingManagerPtr, tenantId, entityType, addedIds, &isRead);
		if (!isRead){
			errorMessage = QStringLiteral("The roles and groups of the user could not be checked. Please try again.");

			return false;
		}

		for (const QByteArray& id : std::as_const(addedIds)){
			if (!ownIds.contains(id)){
				errorMessage = refusal.arg(QString::fromUtf8(id));

				return false;
			}
		}

		return true;
	};

	for (const QByteArray& productId : user.GetProducts()){
		const imtauth::IPrincipal::RoleIds previousRoles = previousPtr != nullptr ? previousPtr->GetRoles(productId) : imtauth::IPrincipal::RoleIds();
		if (!areOfOrganization(QByteArrayLiteral("Roles"), previousRoles, user.GetRoles(productId), QStringLiteral("The role '%1' does not belong to this organization"))){
			return false;
		}
	}

	const imtauth::IUserGroupInfo::GroupIds previousGroups = previousPtr != nullptr ? previousPtr->GetGroups() : imtauth::IUserGroupInfo::GroupIds();

	return areOfOrganization(QByteArrayLiteral("UserGroups"), previousGroups, user.GetGroups(), QStringLiteral("The group '%1' does not belong to this organization"));
}


/**
	Check a change of the account of a user, which acts in all products and organizations. An organization changes only
	the accounts it created; outside of organizations the caller needs the permission in every product where the user
	has a role. One's own account is not bound.
	\param bindingManagerPtr Reads the organization that created the user.
*/
inline bool CheckSharedUserChange(
			const imtgql::IGqlContext* gqlContextPtr,
			const imtauth::ITenantEntityBindingManager* bindingManagerPtr,
			const QByteArray& userId,
			const imtauth::IPrincipal& user,
			const QByteArray& permission,
			QString& errorMessage)
{
	const imtauth::IUserInfo* callerPtr = gqlContextPtr != nullptr ? gqlContextPtr->GetUserInfo() : nullptr;
	if (callerPtr == nullptr || callerPtr->IsAdmin() || gqlContextPtr->GetUserId() == userId){
		return true;
	}

	const QByteArray tenantId = gqlContextPtr->GetTenantId();
	if (!tenantId.isEmpty()){
		bool isRead = bindingManagerPtr != nullptr;
		if (isRead && bindingManagerPtr->HasBinding(tenantId, s_createdUsersEntityType, userId, &isRead)){
			return true;
		}

		errorMessage = isRead
					? QStringLiteral("This account was not created by the organization. Its name, login, e-mail and sign-in can be changed only by the user or the system administrator.")
					: QStringLiteral("The account could not be checked. Please try again.");

		return false;
	}

	for (const QByteArray& productId : user.GetProducts()){
		if (!imtauth::HasPermission(callerPtr->GetPermissions(productId), permission)){
			errorMessage = QStringLiteral("The user also works in the product '%1', where you may not change it").arg(QString::fromUtf8(productId));

			return false;
		}
	}

	return true;
}


inline bool CheckGroupPermissions(
			const QByteArray& productId,
			const QByteArrayList& heldPermissions,
			const QByteArrayList& grantedPermissions,
			QString& errorMessage)
{
	for (const QByteArray& permission : grantedPermissions){
		if (!imtauth::HasPermission(heldPermissions, permission)){
			errorMessage = QStringLiteral("The group gives permissions in the product '%1' that you do not hold").arg(QString::fromUtf8(productId));

			return false;
		}
	}

	return true;
}


/**
	Check what joining a group gives in the other products: the caller has to hold it there.
*/
inline bool CheckGroupGrantsInOtherProducts(
			const imtgql::IGqlContext* gqlContextPtr,
			const imtauth::IUserGroupInfo& group,
			QString& errorMessage)
{
	const imtauth::IUserInfo* callerPtr = gqlContextPtr != nullptr ? gqlContextPtr->GetUserInfo() : nullptr;
	if (callerPtr == nullptr || callerPtr->IsAdmin() || !gqlContextPtr->GetTenantId().isEmpty()){
		return true;
	}

	for (const QByteArray& productId : group.GetProducts()){
		if (productId != gqlContextPtr->GetProductId() && !CheckGroupPermissions(productId, callerPtr->GetPermissions(productId), group.GetPermissions(productId), errorMessage)){
			return false;
		}
	}

	return true;
}


static const inline QByteArray s_changeUserPermission = QByteArrayLiteral("/Administration/Users/Edit/Change");


/**
	Get the systems the user signs in with. A user without any signs in with the password (empty ID).
*/
inline QSet<QByteArray> GetEnabledSystemIds(const imtauth::IUserInfo& user)
{
	const imtauth::IUserInfo::SystemInfoList systemInfos = user.GetSystemInfos();
	if (systemInfos.isEmpty()){
		return {QByteArray()};
	}

	QSet<QByteArray> systemIds;
	for (const imtauth::IUserInfo::SystemInfo& systemInfo : systemInfos){
		if (systemInfo.enabled){
			systemIds.insert(systemInfo.systemId);
		}
	}

	return systemIds;
}


/**
	Check a change of the account of a stored user, the same for each way of storing a user.
*/
inline bool CheckUserAccountChange(
			const imtgql::IGqlContext* gqlContextPtr,
			const imtauth::ITenantEntityBindingManager* bindingManagerPtr,
			const QByteArray& userId,
			const imtauth::IUserInfo& previous,
			const imtauth::IUserInfo& current,
			QString& errorMessage)
{
	const bool isChanged = previous.GetId() != current.GetId() || previous.GetName() != current.GetName() || previous.GetMail() != current.GetMail()
				|| previous.IsEnabled() != current.IsEnabled() || previous.GetPasswordHash() != current.GetPasswordHash()
				|| GetEnabledSystemIds(previous) != GetEnabledSystemIds(current);

	return !isChanged || CheckSharedUserChange(gqlContextPtr, bindingManagerPtr, userId, previous, s_changeUserPermission, errorMessage);
}


/**
	Visit every newly joined group and its parents once. A missing group makes the check incomplete.
*/
template<class TCheck>
inline bool CheckJoinedUserGroupsWith(
			const imtauth::IUserGroupInfoProvider* groupProviderPtr,
			const QByteArrayList& previousGroups,
			const QByteArrayList& groups,
			QString& errorMessage,
			const TCheck& check)
{
	QSet<QByteArray> checkedGroupIds(previousGroups.cbegin(), previousGroups.cend());
	QByteArrayList pendingGroupIds = groups;
	while (!pendingGroupIds.isEmpty()){
		const QByteArray groupId = pendingGroupIds.takeFirst();
		if (checkedGroupIds.contains(groupId)){
			continue;
		}

		checkedGroupIds.insert(groupId);

		const imtauth::IUserGroupInfoSharedPtr groupPtr = groupProviderPtr != nullptr ? groupProviderPtr->GetUserGroup(groupId) : imtauth::IUserGroupInfoSharedPtr();
		if (!groupPtr.IsValid()){
			errorMessage = QStringLiteral("Unable to read the group '%1'").arg(QString::fromUtf8(groupId));

			return false;
		}

		if (!check(*groupPtr)){
			return false;
		}

		pendingGroupIds += groupPtr->GetParentGroups();
	}

	return true;
}


inline bool CheckJoinedUserGroups(
			const imtgql::IGqlContext* gqlContextPtr,
			const imtauth::IUserGroupInfoProvider* groupProviderPtr,
			const QByteArrayList& previousGroups,
			const QByteArrayList& groups,
			QString& errorMessage)
{
	return CheckJoinedUserGroupsWith(groupProviderPtr, previousGroups, groups, errorMessage, [&](const imtauth::IUserGroupInfo& group){
		return CheckGroupGrantsInOtherProducts(gqlContextPtr, group, errorMessage);
	});
}


/**
	Tell whether the group gets members it did not have: they receive all its permissions.
*/
inline bool HasNewGroupMembers(const QByteArrayList& previousUsers, const QByteArrayList& users)
{
	const QSet<QByteArray> previousSet(previousUsers.cbegin(), previousUsers.cend());
	for (const QByteArray& userId : users){
		if (!previousSet.contains(userId)){
			return true;
		}
	}

	return false;
}


/**
	Check that a change of a user or a group leaves the assignments of the other products as they are.
	\param previousPtr The stored object, null for a new one.
*/
inline bool CheckOtherProductsUnchanged(
			const imtgql::IGqlContext* gqlContextPtr,
			const imtauth::IPrincipal* previousPtr,
			const imtauth::IPrincipal& current,
			QString& errorMessage)
{
	const imtauth::IUserInfo* userInfoPtr = gqlContextPtr != nullptr ? gqlContextPtr->GetUserInfo() : nullptr;
	if (userInfoPtr != nullptr && userInfoPtr->IsAdmin()){
		return true;
	}

	const QByteArray ownProductId = gqlContextPtr != nullptr ? gqlContextPtr->GetProductId() : QByteArray();
	const QByteArrayList previousProducts = previousPtr != nullptr ? previousPtr->GetProducts() : QByteArrayList();
	for (const QByteArray& productId : previousProducts + current.GetProducts()){
		const QByteArrayList previousRoles = previousPtr != nullptr ? previousPtr->GetRoles(productId) : QByteArrayList();
		const QByteArrayList previousPermissions = previousPtr != nullptr ? previousPtr->GetLocalPermissions(productId) : QByteArrayList();
		if (productId != ownProductId
					&& (previousRoles != current.GetRoles(productId) || previousPermissions != current.GetLocalPermissions(productId))){
			errorMessage = QStringLiteral("The data of the product '%1' is not available in this context").arg(QString::fromUtf8(productId));

			return false;
		}
	}

	return true;
}


} // namespace imtauthgql
