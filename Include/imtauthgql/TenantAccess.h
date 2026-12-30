// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
#pragma once


// Qt includes
#include <QtCore/QByteArray>
#include <QtCore/QString>
#include <QtCore/QVariantMap>

// ImtCore includes
#include <imtauth/ITenantManager.h>
#include <imtauth/ITenantMembershipManager.h>
#include <imtbase/IObjectCollection.h>
#include <imtgql/CGqlRequest.h>


namespace imtauthgql
{


// Leaves of the permission tree of an organization (\see imtauth::COrganizationsPermissionsProviderComp).
static const inline QByteArray s_changeOrganizationNamePermission = QByteArrayLiteral("/OrganizationManagement/Edit/ChangeName");
static const inline QByteArray s_changeOrganizationDescriptionPermission = QByteArrayLiteral("/OrganizationManagement/Edit/ChangeDescription");
static const inline QByteArray s_inviteOrganizationMemberPermission = QByteArrayLiteral("/OrganizationManagement/Members/Edit/Invite");
static const inline QByteArray s_excludeOrganizationMemberPermission = QByteArrayLiteral("/OrganizationManagement/Members/Edit/Exclude");
static const inline QByteArray s_changeOrganizationMemberRolePermission = QByteArrayLiteral("/OrganizationManagement/Members/Edit/ChangeRole");
static const inline QByteArray s_viewOrganizationMembersPermission = QByteArrayLiteral("/OrganizationManagement/Members/View");
static const inline QByteArray s_viewOrganizationRolesPermission = QByteArrayLiteral("/OrganizationManagement/Roles/View");
static const inline QByteArray s_changeOrganizationRolePermission = QByteArrayLiteral("/OrganizationManagement/Roles/Edit/Change");
static const inline QByteArray s_viewOrganizationGroupsPermission = QByteArrayLiteral("/OrganizationManagement/Groups/View");
static const inline QByteArray s_changeOrganizationGroupPermission = QByteArrayLiteral("/OrganizationManagement/Groups/Edit/Change");
static const inline QByteArray s_viewOrganizationPermissionsPermission = QByteArrayLiteral("/OrganizationManagement/Permissions/View");
static const inline QByteArray s_changeOrganizationPermissionsPermission = QByteArrayLiteral("/OrganizationManagement/Permissions/Change");
static const inline QByteArray s_viewOrganizationConnectionsPermission = QByteArrayLiteral("/OrganizationManagement/Connections/View");
static const inline QByteArray s_viewOrganizationConnectionCodePermission = QByteArrayLiteral("/OrganizationManagement/Connections/ViewCode");
static const inline QByteArray s_connectOrganizationPermission = QByteArrayLiteral("/OrganizationManagement/Connections/Edit/Connect");
static const inline QByteArray s_removeOrganizationConnectionPermission = QByteArrayLiteral("/OrganizationManagement/Connections/Edit/Remove");
static const inline QByteArray s_viewContractsPermission = QByteArrayLiteral("/OrganizationManagement/Contracts/View");
static const inline QByteArray s_editContractsPermission = QByteArrayLiteral("/OrganizationManagement/Contracts/Edit");
static const inline QByteArray s_approveContractsPermission = QByteArrayLiteral("/OrganizationManagement/Contracts/Approve");
static const inline QByteArray s_signContractsPermission = QByteArrayLiteral("/OrganizationManagement/Contracts/Sign");
static const inline QByteArray s_giveContractPermissionsPermission = QByteArrayLiteral("/OrganizationManagement/Contracts/Give");
static const inline QByteArray s_distributeContractPermissionsPermission = QByteArrayLiteral("/OrganizationManagement/Contracts/Distribute");
static const inline QByteArray s_editPartyRolesPermission = QByteArrayLiteral("/OrganizationManagement/PartyRoles/Edit");
static const inline QByteArray s_editContractTypesPermission = QByteArrayLiteral("/OrganizationManagement/ContractTypes/Edit");
static const inline QByteArray s_editDirectoryProfilePermission = QByteArrayLiteral("/OrganizationManagement/Directory/Edit");
static const inline QByteArray s_transferDocumentsPermission = QByteArrayLiteral("/OrganizationManagement/Documents/Transfer");
static const inline QByteArray s_viewOrganizationAuditPermission = QByteArrayLiteral("/OrganizationManagement/Audit/View");
static const inline QByteArray s_viewOrganizationSecurityAuditPermission = QByteArrayLiteral("/OrganizationManagement/Audit/ViewSecurity");
/**
	Every leaf that edits the organization itself, or its members.
*/
QByteArrayList GetEditOrganizationPermissions();
QByteArrayList GetEditOrganizationMemberPermissions();

/**
	Check that the caller may remove the organization: its creator, its owner or a superuser.
	An organization is shared by all products, so no permission of a product role removes it.
	\param tenantPtr The organization, null when it could not be read: that refuses.
*/
bool CheckTenantRemovalAccess(const imtgql::IGqlContext* gqlContextPtr, const imtauth::ITenantInfo* tenantPtr, QString& errorMessage);

/**
	Tell whether the organization permissions held include any of the requested ones (\see imtauth::HasPermission).
*/
bool HasAnyOrganizationPermission(const QByteArrayList& heldPermissions, const QByteArrayList& requestedPermissions);


/**
	What a user is to an organization, read once: its owner, its creator or an active member with the organization permissions
	of the membership. The system administrators are not told apart here: the callers decide whether they pass.
*/
struct TenantUserAccess
{
	// False when the organization is not found or could not be read
	bool isTenantRead = false;
	QByteArray ownerId;
	bool isOwner = false;
	bool isCreator = false;
	// A membership is stored, active or not; it is not looked for when the user is the owner or the creator
	bool hasMembership = false;
	bool isMember = false;
	// Of the active membership
	QByteArrayList permissions;

	bool IsOwnerOrCreator() const;

	/**
		The owner, the creator or an active member.
	*/
	bool WorksInTenant() const;

	/**
		The owner and the creator hold every permission, a member the ones of its membership.
		\param requestedPermissions	Any one of them is enough.
	*/
	bool Holds(const QByteArrayList& requestedPermissions) const;
};

/**
	\param membershipManagerPtr	May be null: then only the owner and the creator are recognized.
	\param userId	Empty for a request without a user, which is nothing to any organization.
*/
TenantUserAccess ReadTenantUserAccess(
			const imtauth::ITenantManager& tenantManager,
			const imtauth::ITenantMembershipManager* membershipManagerPtr,
			const QByteArray& userId,
			const QByteArray& tenantId);

/**
	Which of the users hold any one of the permissions in the organization, or own or created it. The organization and the
	memberships are read once. A user whose membership could not be read is left out.
*/
QSet<QByteArray> FilterUsersHolding(
			const imtauth::ITenantManager& tenantManager,
			const imtauth::ITenantMembershipManager* membershipManagerPtr,
			const QByteArrayList& userIds,
			const QByteArray& tenantId,
			const QByteArrayList& requestedPermissions);

/**
	Notify a change of an organization as a collection notifies the change of an element.
	\param tenantId	Empty when the change may concern other organizations too.
*/
void NotifyTenantChanged(istd::IChangeable& model, const QByteArray& tenantId);

/**
	Access to the data of the organization: system administrators, and otherwise
	the organization of the request context, or (without a context) its owner, creator and members.
*/
bool HasTenantIsolationAccess(
			const imtauth::ITenantManager& tenantManager,
			const imtauth::ITenantMembershipManager* membershipManagerPtr,
			const imtgql::CGqlRequest& gqlRequest,
			const QByteArray& tenantId,
			QString& errorMessage);

/**
	Management of the organization: system administrators, its owner and creator,
	and members holding any of \c requiredOrgPermissions; never from the context of another organization.
*/
bool HasTenantManageAccess(
			const imtauth::ITenantManager& tenantManager,
			const imtauth::ITenantMembershipManager* membershipManagerPtr,
			const imtgql::CGqlRequest& gqlRequest,
			const QByteArray& tenantId,
			const QByteArrayList& requiredOrgPermissions,
			QString& errorMessage);

/**
	Creation of an organization: system administrators, and users holding /OrganizationManagement/Add.
	Inside an organization the new one is its sub-organization, so the scope of the organization must contain the permission too.
*/
bool CanCreateOrganization(const imtgql::IGqlContext& context);

/**
	Check a change of the permission scope of an organization: its creator, the superuser and the owner of a sub-organization
	change it (imtauth::IsTenantPermissionScopeEditor), and a sub-organization gets nothing its parent lacks.
	The scope of an organization set up for a partner is changed here only by the superuser (see CheckPartnerTenantPermissions).
	An unchanged scope always passes.
	\param creatorId	The creator of the organization; without one only the superuser and the owner of a sub-organization change the scope.
	\param creatorTenantId	The organization that set this one up for its partner; empty for every other organization.
*/
bool CheckTenantPermissionsChange(
			const imtauth::ITenantManager& tenantManager,
			const QByteArray& creatorId,
			const QByteArray& ownerId,
			const QByteArray& parentTenantId,
			const QByteArray& creatorTenantId,
			const QByteArrayList& currentPermissions,
			const QByteArrayList& newPermissions,
			const QByteArray& contextUserId,
			bool isSuperuser,
			QString& errorMessage);

/**
	Check a change of the owner of an organization: only its current owner gives it away, and only to a member of it.
	The creator and the holders of organization permissions do not change the owner.
	\param isSuperuser	The caller changes the owner of any organization; the new owner is still a member of it.
*/
bool CheckTenantOwnerChange(
			const imtauth::ITenantMembershipManager& membershipManager,
			const imtauth::ITenantInfo& tenant,
			const QByteArray& newOwnerId,
			const QByteArray& contextUserId,
			bool isSuperuser,
			QString& errorMessage);

/**
	Check that the scope of an organization set up for a partner grants nothing the organization that set it up lacks.
	It is checked when the scope is chosen: the partner is independent, so narrowing the other organization later leaves it as it is.
	A removed organization bounds nothing, only the superuser changes the scope then.
*/
bool CheckPartnerTenantPermissions(
			const imtauth::ITenantManager& tenantManager,
			const QByteArray& creatorTenantId,
			const QByteArrayList& permissions,
			QString& errorMessage);

/**
	Narrow the scopes of all sub-organizations to the stored scope of the organization.
	Call it after every save of a stored organization: it writes only the scopes that change, so a retry completes a cascade that failed earlier.
*/
bool NarrowSubOrganizationPermissions(imtauth::ITenantManager& tenantManager, const QByteArray& tenantId, QString& errorMessage);

/**
	Check the removal of organizations: an organization with sub-organizations is removed only together with all of them.
*/
bool CheckTenantRemoval(const imtauth::ITenantManager& tenantManager, const QByteArrayList& tenantIds, QString& errorMessage);

/**
	\overload The sub-organizations are read from the collection of the organizations.
*/
bool CheckTenantRemoval(const imtbase::IObjectCollection& tenantCollection, const QByteArrayList& tenantIds, QString& errorMessage);

/**
	The membership events of an organization about to be removed.
	The database removes the memberships with the organization and tells nobody: read them before the removal.
*/
QList<QVariantMap> CollectMembershipRemovals(const imtauth::ITenantMembershipManager& membershipManager, const QByteArray& tenantId, const QString& tenantName);

/**
	Tell the members of removed organizations that their membership ended, as the membership manager does for a single member.
*/
void PublishMembershipRemovals(imtauth::ITenantMembershipManager& membershipManager, const QList<QVariantMap>& removals);


} // namespace imtauthgql

