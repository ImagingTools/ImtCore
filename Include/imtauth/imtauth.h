// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QDateTime>
#include <QtCore/QHash>
#include <QtCore/QJsonDocument>
#include <QtCore/QJsonObject>
#include <QtCore/QSet>
#include <QtCore/QString>

// ImtCore includes
#include <imtbase/IObjectCollection.h>
#include <imtauth/IUserInfo.h>
#include <imtauth/IUserGroupInfo.h>
#include <imtauth/IRoleInfoProvider.h>
#include <imtauth/IUserGroupInfoProvider.h>
#include <imtauth/ITenantConnectionRequestManager.h>
#include <imtauth/ITenantMembershipManager.h>
#include <imtauth/IJwtSessionController.h>


/**
	Library containing interface and implementation related to user authentification and authorization.
*/
namespace imtauth
{


inline QString GetUserName(const imtbase::IObjectCollection& userCollection, const QByteArray& userId)
{
	if (userId.isEmpty()){
		return QString();
	}

	QString userName = userCollection.GetElementInfo(userId, imtbase::ICollectionInfo::EIT_NAME).toString();
	if (userName.isEmpty()){
		imtbase::IObjectCollection::DataPtr dataPtr;
		if (userCollection.GetObjectData(userId, dataPtr)){
			const imtauth::IUserInfo* userInfoPtr = dynamic_cast<const imtauth::IUserInfo*>(dataPtr.GetPtr());
			if (userInfoPtr != nullptr){
				userName = userInfoPtr->GetName();
			}
		}
	}

	return userName;
}


/**
	The groups of the user with their parent groups: a member of a group is a member of its parent groups too.
	\param parentGroupsCachePtr Optional cache of successful group reads, scoped to a single operation.
	\return False when the user or one of the groups could not be read; the groups read are given.
*/
inline bool ReadUserGroupIds(
			const imtbase::IObjectCollection& userCollection,
			const imtbase::IObjectCollection& groupCollection,
			const QByteArray& userId,
			QSet<QByteArray>& groupIds,
			QHash<QByteArray, IUserGroupInfo::GroupIds>* parentGroupsCachePtr = nullptr)
{
	imtbase::IObjectCollection::DataPtr userDataPtr;
	const IUserInfo* userInfoPtr = nullptr;
	if (!userId.isEmpty() && userCollection.GetObjectData(userId, userDataPtr)){
		userInfoPtr = dynamic_cast<const IUserInfo*>(userDataPtr.GetPtr());
	}

	if (userInfoPtr == nullptr){
		return false;
	}

	bool isRead = true;
	QByteArrayList pendingGroupIds = userInfoPtr->GetGroups();
	while (!pendingGroupIds.isEmpty()){
		const QByteArray groupId = pendingGroupIds.takeFirst();
		if (groupId.isEmpty() || groupIds.contains(groupId)){
			continue;
		}

		groupIds.insert(groupId);

		if (parentGroupsCachePtr != nullptr){
			const auto cached = parentGroupsCachePtr->constFind(groupId);
			if (cached != parentGroupsCachePtr->constEnd()){
				pendingGroupIds.append(cached.value());

				continue;
			}
		}

		imtbase::IObjectCollection::DataPtr groupDataPtr;
		const IUserGroupInfo* groupInfoPtr = nullptr;
		if (groupCollection.GetObjectData(groupId, groupDataPtr)){
			groupInfoPtr = dynamic_cast<const IUserGroupInfo*>(groupDataPtr.GetPtr());
		}

		if (groupInfoPtr == nullptr){
			isRead = false;

			continue;
		}

		const IUserGroupInfo::GroupIds parentGroupIds = groupInfoPtr->GetParentGroups();
		if (parentGroupsCachePtr != nullptr){
			parentGroupsCachePtr->insert(groupId, parentGroupIds);
		}
		pendingGroupIds.append(parentGroupIds);
	}

	return isRead;
}


/**
	Tell whether the given permission is among the ones held.

	A permission is the full path of its feature ("/Administration/Users/Edit/Add").
	The requested permission is held when it is held as such, or - for a group of
	the tree - when a permission inside it is held. A feature id alone names no
	permission: the same id appears under many parents.

	\param includeDescendants	whether a held descendant of the requested path
		counts. Without it only the requested node itself is matched, e.g. to tell
		which nodes of a permission tree are selected.

	This is the one place that rule is written down: every check of "does this
	user hold that permission" is to go through here, whatever container the
	held permissions come in (a list, a set of allowed ones, ...).
*/
template <class PermissionsType>
inline bool HasPermission(const PermissionsType& userPermissions, const QByteArray& permissionId, bool includeDescendants = true)
{
	if (!permissionId.startsWith('/')){
		return false;
	}

	if (userPermissions.contains(permissionId)){
		return true;
	}

	if (!includeDescendants){
		return false;
	}

	for (const QByteArray& userPermission : userPermissions){
		if (userPermission.size() > permissionId.size()
					&& userPermission.startsWith(permissionId)
					&& userPermission.at(permissionId.size()) == '/'){
			return true;
		}
	}

	return false;
}


/**
	Tell whether a request running under the permission path may use something declared with these permissions:
	the path is one of them or lies inside one of them, never above them.
*/
inline bool IsPermissionPathDeclared(const QByteArrayList& declaredPermissions, const QByteArray& permissionPath)
{
	const QByteArrayList pathPermissions{permissionPath};
	for (const QByteArray& declaredPermission : declaredPermissions){
		if (HasPermission(pathPermissions, declaredPermission)){
			return true;
		}
	}

	return false;
}


/**
	Check if including the parent role into the role would close a cycle of parent roles.
*/
inline bool CreatesRoleCycle(const IRoleInfoProvider* roleProviderPtr, const QByteArray& roleId, const QByteArray& parentRoleId)
{
	if (parentRoleId == roleId){
		return true;
	}

	if (roleProviderPtr == nullptr || roleId.isEmpty()){
		return false;
	}

	QByteArrayList pendingRoleIds = {parentRoleId};
	QSet<QByteArray> visitedRoleIds;
	while (!pendingRoleIds.isEmpty()){
		const QByteArray currentRoleId = pendingRoleIds.takeFirst();
		if (currentRoleId == roleId){
			return true;
		}
		if (visitedRoleIds.contains(currentRoleId)){
			continue;
		}
		visitedRoleIds.insert(currentRoleId);

		IRoleUniquePtr rolePtr = roleProviderPtr->GetRole(currentRoleId);
		if (rolePtr.IsValid()){
			pendingRoleIds += rolePtr->GetIncludedRoles();
		}
	}

	return false;
}


/**
	Check if adding the parent group to the group would close a cycle of parent groups.
*/
inline bool CreatesGroupCycle(const IUserGroupInfoProvider* groupProviderPtr, const QByteArray& groupId, const QByteArray& parentGroupId)
{
	if (parentGroupId == groupId){
		return true;
	}

	if (groupProviderPtr == nullptr || groupId.isEmpty()){
		return false;
	}

	QByteArrayList pendingGroupIds = {parentGroupId};
	QSet<QByteArray> visitedGroupIds;
	while (!pendingGroupIds.isEmpty()){
		const QByteArray currentGroupId = pendingGroupIds.takeFirst();
		if (currentGroupId == groupId){
			return true;
		}
		if (visitedGroupIds.contains(currentGroupId)){
			continue;
		}
		visitedGroupIds.insert(currentGroupId);

		IUserGroupInfoSharedPtr groupPtr = groupProviderPtr->GetUserGroup(currentGroupId);
		if (groupPtr.IsValid()){
			pendingGroupIds += groupPtr->GetParentGroups();
		}
	}

	return false;
}


/**
	Keep of \c permissions only those inside \c scope, the permission scope of an organization.
*/
inline QByteArrayList RestrictPermissions(const QByteArrayList& permissions, const QByteArrayList& scope)
{
	QByteArrayList retVal;
	for (const QByteArray& permission : permissions){
		if (HasPermission(scope, permission, false) && !retVal.contains(permission)){
			retVal.append(permission);
		}
	}

	return retVal;
}


/**
	ID of the filter parameter (iprm::IIdParam) that selects the roles of one product.
*/
static const inline QByteArray s_roleProductFilterId = QByteArrayLiteral("RoleProductFilter");


/**
	Login of the superuser; it cannot be changed.
*/
static const inline QByteArray s_superuserLogin = QByteArrayLiteral("su");


/**
	Prefix of a token a server issues for the server of another product. A personal token of a user never has it.
*/
static const inline QByteArray s_serverTokenPrefix = QByteArrayLiteral("imt_srv_");


inline bool IsServerToken(const QByteArray& token)
{
	return token.startsWith(s_serverTokenPrefix);
}


/**
	Claim of a session token naming the product whose server opened the session; absent for a session opened at the
	authorization server directly.
*/
static const inline QString s_jwtProductIdClaim = QStringLiteral("productId");


struct SessionTokenClaims
{
	QByteArray userId;
	QByteArray tenantId;
	QByteArray sessionId;
	/// The product whose server opened the session; empty for a session opened at the authorization server directly.
	QByteArray productId;
	qint64 expSecs = 0;
};


/**
	Read the claims of a session token. The signature is not checked: the token must be validated, see CheckSessionToken.
*/
inline bool ParseSessionTokenClaims(const QByteArray& jwt, SessionTokenClaims& claims)
{
	claims = SessionTokenClaims();

	const QByteArrayList parts = jwt.split('.');
	if (parts.size() != 3){
		return false;
	}

	const QByteArray json = QByteArray::fromBase64(parts[1], QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
	const QJsonObject payloadObj = QJsonDocument::fromJson(json).object();
	if (payloadObj.isEmpty()){
		return false;
	}

	claims.userId = payloadObj.value(QStringLiteral("userId")).toString().toUtf8();
	claims.tenantId = payloadObj.value(QStringLiteral("tenantId")).toString().toUtf8();
	claims.sessionId = payloadObj.value(QStringLiteral("sessionId")).toString().toUtf8();
	claims.productId = payloadObj.value(s_jwtProductIdClaim).toString().toUtf8();
	// toInt() truncates and gives 0 outside of 32 bits
	claims.expSecs = static_cast<qint64>(payloadObj.value(QStringLiteral("exp")).toDouble());

	return true;
}


enum SessionTokenCheck
{
	/// Signed, of a user, and its session lives.
	STC_VALID,
	/// Expired, or its session is closed: the client authenticates again.
	STC_REAUTHENTICATE,
	/// Not a valid session token of a user.
	STC_INVALID,
	/// The token or its session could not be checked.
	STC_UNCHECKED
};


/**
	Check a session token: its signature, its expiry and its session.
	\param isExpiryAccepted	An expired token holds while its session lives (an established subscription only).
*/
inline SessionTokenCheck CheckSessionToken(
			const IJwtSessionController& controller,
			const QByteArray& token,
			bool isExpiryAccepted,
			SessionTokenClaims& claims,
			QString& message)
{
	const IJwtSessionController::JwtState state = controller.ValidateJwt(token);
	if (state == IJwtSessionController::JS_NONE){
		message = QStringLiteral("JWT validation temporarily unavailable.");

		return STC_UNCHECKED;
	}
	if (state != IJwtSessionController::JS_OK && state != IJwtSessionController::JS_EXPIRED){
		message = QStringLiteral("Invalid JWT token.");

		return STC_INVALID;
	}

	// The claims are signed: the controller checks the signature before the expiration
	if (!ParseSessionTokenClaims(token, claims) || claims.userId.isEmpty() || claims.sessionId.isEmpty() || claims.expSecs <= 0){
		message = QStringLiteral("Invalid JWT token.");

		return STC_INVALID;
	}

	if (!isExpiryAccepted && claims.expSecs < QDateTime::currentSecsSinceEpoch()){
		message = QStringLiteral("JWT token expired.");

		return STC_REAUTHENTICATE;
	}

	bool isChecked = false;
	const bool isSessionValid = controller.ValidateSession(claims.sessionId, &isChecked);
	if (!isChecked){
		message = QStringLiteral("The session could not be checked.");

		return STC_UNCHECKED;
	}
	if (!isSessionValid){
		message = QStringLiteral("The session of the token is closed.");

		return STC_REAUTHENTICATE;
	}
	if (state == IJwtSessionController::JS_EXPIRED && !isExpiryAccepted){
		message = QStringLiteral("JWT token expired.");

		return STC_REAUTHENTICATE;
	}

	return STC_VALID;
}


/**
	Read the product whose server opened the session of a token. The token must have been validated before.
*/
inline QByteArray GetJwtProductId(const QByteArray& jwt)
{
	const QByteArrayList parts = jwt.split('.');
	if (parts.size() != 3){
		return QByteArray();
	}

	const QByteArray json = QByteArray::fromBase64(parts[1], QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);

	return QJsonDocument::fromJson(json).object().value(s_jwtProductIdClaim).toString().toUtf8();
}


/**
	Permission to create an organization.
*/
static const inline QByteArray s_addOrganizationPermission = QByteArrayLiteral("/OrganizationManagement/Add");

// Explicit server-token delegation for a verified superuser password reset.
static const inline QByteArray s_resetUserPasswordPermission = QByteArrayLiteral("/ResetUserPassword");


/**
	Permissions to open the organizations page and list. Everyone who belongs to an organization or is invited to one holds them.
*/
inline QByteArrayList GetOrganizationAccessPermissions()
{
	return {QByteArrayLiteral("/OrganizationManagement/ViewPage"), QByteArrayLiteral("/OrganizationManagement/View")};
}


/**
	The management of an organization from inside it: its owner and its creator hold this root, a member what the membership gives.
*/
static const inline QByteArray s_organizationManagementPermission = QByteArrayLiteral("/OrganizationManagement");


/**
	Tell whether the permission manages the inside of an organization (members, roles, groups, connections...).
	It is held only inside the organization, through the ownership or the membership, never through a product role;
	listing, creating and removing organizations are permissions of the product.
*/
inline bool IsOrganizationInternalPermission(const QByteArray& permission)
{
	static const QByteArrayList productPermissions = GetOrganizationAccessPermissions()
				+ QByteArrayList{s_addOrganizationPermission, QByteArrayLiteral("/OrganizationManagement/Remove")};

	return permission.startsWith(s_organizationManagementPermission + '/') && !productPermissions.contains(permission);
}


/**
	Tell whether the user belongs to the organization as its owner, its creator or an active member; contracts do not count.
	\param organizationPermissionsPtr [optional] The permissions of the user inside the organization: all of them
		(s_organizationManagementPermission) for the owner and the creator, those of the membership for a member.
	\param isReadPtr [optional] Cleared when the membership could not be read; never set.
*/
inline bool IsOrganizationMember(
			const QByteArray& tenantId,
			const QByteArray& ownerId,
			const QByteArray& creatorId,
			const QByteArray& userId,
			const ITenantMembershipManager* membershipManagerPtr,
			QByteArrayList* organizationPermissionsPtr = nullptr,
			bool* isReadPtr = nullptr)
{
	if (organizationPermissionsPtr != nullptr){
		organizationPermissionsPtr->clear();
	}

	if (userId.isEmpty() || tenantId.isEmpty()){
		return false;
	}

	if (userId == ownerId || userId == creatorId){
		if (organizationPermissionsPtr != nullptr){
			*organizationPermissionsPtr = {s_organizationManagementPermission};
		}

		return true;
	}

	if (membershipManagerPtr == nullptr){
		return false;
	}

	bool isMembershipRead = true;
	ITenantMembershipUniquePtr membershipPtr = membershipManagerPtr->FindMembership(userId, tenantId, &isMembershipRead);
	if (!isMembershipRead && isReadPtr != nullptr){
		*isReadPtr = false;
	}

	if (!membershipPtr.IsValid() || !membershipPtr->IsActive()){
		return false;
	}

	if (organizationPermissionsPtr != nullptr){
		*organizationPermissionsPtr = membershipPtr->GetOrganizationPermissions();
	}

	return true;
}


/**
	Tell whether the permission administers the users, roles or groups of the product.
	Inside an organization the organization permissions apply to them instead.
*/
inline bool IsUserAdministrationPermission(const QByteArray& permission)
{
	return permission.startsWith("/Administration/Users/")
				|| permission.startsWith("/Administration/Roles/")
				|| permission.startsWith("/Administration/Groups/");
}


/**
	Select the declared permissions that apply in the context of a check: inside an organization its organization
	permissions instead of the product administration of users, roles and groups, outside of one the product permissions only.
*/
inline QByteArrayList SelectApplicablePermissions(const QByteArrayList& declaredPermissions, bool isInOrganization)
{
	QByteArrayList retVal;
	for (const QByteArray& permission : declaredPermissions){
		const bool isApplicable = IsOrganizationInternalPermission(permission)
					? isInOrganization
					: !(isInOrganization && IsUserAdministrationPermission(permission));
		if (isApplicable){
			retVal.append(permission);
		}
	}

	return retVal;
}


/**
	Get the permissions held for a check of the applicable ones. The organization permissions come from the ownership,
	which holds all of them, or the membership, never from the permissions of a role.
*/
inline QByteArrayList CollectHeldPermissions(
			const QByteArrayList& userPermissions,
			const QByteArrayList& organizationPermissions,
			const QByteArrayList& applicablePermissions)
{
	QByteArrayList retVal = userPermissions;
	retVal.removeIf([](const QByteArray& permission){
		return IsOrganizationInternalPermission(permission);
	});

	if (!organizationPermissions.contains(s_organizationManagementPermission)){
		return retVal + organizationPermissions;
	}

	for (const QByteArray& permission : applicablePermissions){
		if (IsOrganizationInternalPermission(permission)){
			retVal.append(permission);
		}
	}

	return retVal;
}



/**
	Tell whether the two organizations are linked by an active connection.
*/
inline bool AreTenantsConnected(const ITenantConnectionRequestManager& connectionManager, const QByteArray& tenantId, const QByteArray& otherTenantId)
{
	if (tenantId.isEmpty() || otherTenantId.isEmpty()){
		return false;
	}

	for (const QByteArray& connectionId : connectionManager.GetConnectionIds(tenantId)){
		ITenantConnectionInfoUniquePtr connectionPtr = connectionManager.GetConnection(connectionId);
		if (		connectionPtr.IsValid() &&
					connectionPtr->GetStatus() == ITenantConnectionInfo::CS_ACTIVE &&
					((connectionPtr->GetTenantAId() == tenantId && connectionPtr->GetTenantBId() == otherTenantId) ||
					(connectionPtr->GetTenantAId() == otherTenantId && connectionPtr->GetTenantBId() == tenantId))){
			return true;
		}
	}

	return false;
}


/**
	Tell whether the user may choose the permission scope of a stored organization: its creator, the superuser and,
	in a sub-organization, whose scope the parent bounds, its owner.
*/
inline bool IsTenantPermissionScopeEditor(
			const QByteArray& creatorId,
			const QByteArray& ownerId,
			const QByteArray& parentTenantId,
			const QByteArray& userId,
			bool isSuperuser)
{
	if (isSuperuser){
		return true;
	}

	if (userId.isEmpty()){
		return false;
	}

	return (userId == creatorId) || (!parentTenantId.isEmpty() && userId == ownerId);
}


} // namespace imtauth
