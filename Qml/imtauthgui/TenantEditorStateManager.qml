// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import imtauthgui 1.0
import imtcontrols 1.0

/**
 * TenantEditorStateManager
 *
 * Holds the local UI state and pure logic helpers for the TenantEditor and its sub-pages.
 * The members and the invitations are read a portion at a time (OrganizationMemberDataProvider), not kept here.
 *
 * It does NOT perform any transport — all server operations go through `apiClient`.
 *
 * MUST NOT import imtguigql or SDL modules.
 */
QtObject {
	id: stateManager

	// --- Wired by the orchestrator ---
	property var tenantData: null
	property var apiClient: null
	// Part of the organization permission tree the editor works in; scopes the
	// checks below the same way the GQL senders scope the requests they send.
	property string permissionPath: ""

	// Last received role/group/user data payloads (populated via apiClient signals).
	property var receivedRoleData: null
	property var receivedGroupData: null
	property var receivedUserData: null

	// Current user's organization-level permissions for this tenant.
	// Stored as a plain [ID] array in TenantData; exposed here so all canXxx
	// bindings react when the array is replaced by a fresh server response.
	readonly property var __currentUserOrgPerms: stateManager.tenantData
		? (stateManager.tenantData.m_currentUserOrganizationPermissions || [])
		: []

	// The rights as one value: changes only with them, not when the same list is received again
	readonly property string accessKey: stateManager.isNewTenant ? "" : String(stateManager.tenantData.m_id) + ":" + stateManager.__currentUserOrgPerms.join(";")

	// --- Computed role / permission flags ---
	readonly property bool isNewTenant: stateManager.tenantData
		? (!stateManager.tenantData.m_id || stateManager.tenantData.m_id === "")
		: true

	readonly property bool isCreator: stateManager.tenantData
			&& stateManager.tenantData.m_creatorId
			&& stateManager.tenantData.m_currentUserId
		? stateManager.tenantData.m_currentUserId === stateManager.tenantData.m_creatorId
		: false

	readonly property bool isOwner: stateManager.tenantData
			&& stateManager.tenantData.m_ownerId
			&& stateManager.tenantData.m_currentUserId
		? stateManager.tenantData.m_currentUserId === stateManager.tenantData.m_ownerId
		: false

	// The server decides who edits the permission scope: the creator, the superuser and the owner of a sub-organization
	readonly property bool canEditTenantPermissions: stateManager.isNewTenant
		|| (stateManager.tenantData ? stateManager.tenantData.m_canEditTenantPermissions === true : false)

	readonly property bool isSubOrganization: stateManager.tenantData
		? (stateManager.tenantData.m_parentTenantId !== undefined && stateManager.tenantData.m_parentTenantId !== "")
		: false

	// Full-access users are owner or creator; members with specific org permissions
	// are controlled granularly via __currentUserOrgPerms, not through isAdmin.
	readonly property bool isAdmin: stateManager.isOwner || stateManager.isCreator

	readonly property bool canChangeOrganizationName: stateManager.hasPermission("/OrganizationManagement/Edit/ChangeName")
	readonly property bool canChangeOrganizationDescription: stateManager.hasPermission("/OrganizationManagement/Edit/ChangeDescription")
	readonly property bool canEditOrganization: stateManager.hasAnyPermission(["/OrganizationManagement/Edit/ChangeName", "/OrganizationManagement/Edit/ChangeDescription"])
	// The server decides, no permission gives it: the owner, the creator and the system administrators
	readonly property bool canSwitchOrganizationActive: stateManager.isNewTenant
		|| (stateManager.tenantData ? stateManager.tenantData.m_canSwitchOrganizationActive === true : false)

	readonly property bool canViewOrganizationMembers: stateManager.hasPermission("/OrganizationManagement/Members/View")
	readonly property bool canInviteOrganizationMember: stateManager.hasPermission("/OrganizationManagement/Members/Edit/Invite")
	readonly property bool canExcludeOrganizationMember: stateManager.hasPermission("/OrganizationManagement/Members/Edit/Exclude")
	readonly property bool canChangeOrganizationMember: stateManager.hasPermission("/OrganizationManagement/Members/Edit/ChangeRole")
	readonly property bool canChangeOrganizationMemberRole: stateManager.hasPermission("/OrganizationManagement/Members/Edit/ChangeRole")
	readonly property bool canManageOrganizationMembers: stateManager.hasAnyPermission(["/OrganizationManagement/Members/Edit/Invite", "/OrganizationManagement/Members/Edit/Exclude", "/OrganizationManagement/Members/Edit/ChangeRole"])

	readonly property bool canViewOrganizationRoles: stateManager.hasPermission("/OrganizationManagement/Roles/View")
	readonly property bool canManageOrganizationRoles: stateManager.hasAnyPermission(["/OrganizationManagement/Roles/Edit/Change", "/OrganizationManagement/Roles/Edit/Remove", "/OrganizationManagement/Roles/Edit/Add"])
	readonly property bool canCreateOrganizationRoles: stateManager.canViewOrganizationRoles && stateManager.hasPermission("/OrganizationManagement/Roles/Edit/Add")

	readonly property bool canViewOrganizationGroups: stateManager.hasPermission("/OrganizationManagement/Groups/View")
	readonly property bool canChangeOrganizationGroups: stateManager.hasPermission("/OrganizationManagement/Groups/Edit/Change")
	readonly property bool canManageOrganizationGroups: stateManager.hasAnyPermission(["/OrganizationManagement/Groups/Edit/Change", "/OrganizationManagement/Groups/Edit/Remove", "/OrganizationManagement/Groups/Edit/Add"])

	readonly property bool canViewOrganizationPermissions: stateManager.hasPermission("/OrganizationManagement/Permissions/View")
	readonly property bool canEditOrganizationMemberPermissions: stateManager.hasPermission("/OrganizationManagement/Permissions/Change")

	readonly property bool canViewOrganizationConnections: stateManager.hasPermission("/OrganizationManagement/Connections/View")
	readonly property bool canViewOrganizationConnectionCode: AuthorizationController.connectionCodesEnabled
		&& stateManager.hasPermission("/OrganizationManagement/Connections/ViewCode")
	readonly property bool canConnectOrganization: stateManager.hasPermission("/OrganizationManagement/Connections/Edit/Connect")
	readonly property bool canRemoveOrganizationConnection: stateManager.hasPermission("/OrganizationManagement/Connections/Edit/Remove")
	readonly property bool canManageOrganizationConnections: stateManager.hasAnyPermission(["/OrganizationManagement/Connections/Edit/Connect", "/OrganizationManagement/Connections/Edit/Remove"])

	readonly property bool canViewContracts: stateManager.hasPermission("/OrganizationManagement/Contracts/View")
	readonly property bool canEditContracts: stateManager.hasPermission("/OrganizationManagement/Contracts/Edit")
	readonly property bool canApproveContracts: stateManager.hasPermission("/OrganizationManagement/Contracts/Approve")
	readonly property bool canSignContracts: stateManager.hasPermission("/OrganizationManagement/Contracts/Sign")
	readonly property bool canGiveContractPermissions: stateManager.hasPermission("/OrganizationManagement/Contracts/Give")
	readonly property bool canDistributeContractPermissions: stateManager.hasPermission("/OrganizationManagement/Contracts/Distribute")
	readonly property bool canEditPartyRoles: stateManager.hasPermission("/OrganizationManagement/PartyRoles/Edit")
	readonly property bool canEditContractTypes: stateManager.hasPermission("/OrganizationManagement/ContractTypes/Edit")
	readonly property bool canEditDirectoryProfile: stateManager.hasPermission("/OrganizationManagement/Directory/Edit")

	readonly property bool canViewOrganizationAudit: stateManager.hasPermission("/OrganizationManagement/Audit/View")
	readonly property bool canViewOrganizationSecurityAudit: stateManager.hasPermission("/OrganizationManagement/Audit/ViewSecurity")
	// Computed key for page-list change detection.
	// Changes whenever any page-controlling permission flips (add or remove).
	// TenantEditor watches onPagesConfigKeyChanged to know when to rebuild the page list.
	readonly property string pagesConfigKey:
		(isNewTenant ? "N" : "") +
		(canViewOrganizationMembers ? "M" : "") +
		(canViewOrganizationRoles ? "R" : "") +
		(canViewOrganizationGroups ? "G" : "") +
		(canViewOrganizationPermissions ? "P" : "") +
		(isCreator ? "CR" : "") +
		(isOwner ? "O" : "") +
		(canViewOrganizationConnections ? "VC" : "") +
		(canViewOrganizationConnectionCode ? "VCC" : "") +
		(canConnectOrganization ? "CO" : "") +
		(canViewContracts ? "VK" : "") +
		(canDistributeContractPermissions ? "DK" : "") +
		(canEditPartyRoles || canEditContractTypes ? "EK" : "") +
		(canEditDirectoryProfile ? "ED" : "") +
		(canViewOrganizationAudit ? "VA" : "") +
		(canViewOrganizationSecurityAudit ? "VSA" : "")

	readonly property bool canManageMembers: stateManager.canManageOrganizationMembers
		|| stateManager.canManageOrganizationRoles
		|| stateManager.canManageOrganizationGroups
		|| stateManager.canEditOrganization
		|| stateManager.canManageOrganizationConnections
	readonly property bool isReadOnly: !stateManager.isNewTenant && !stateManager.canManageMembers

	// --- Pure logic helpers ---

	// Client-side checks are UX hints only; server must enforce permissions on every operation.
	// Org-level permissions (the tree of COrganizationsPermissionsProviderComp) are
	// distinct from product-level role permissions and are served via
	// TenantData.currentUserOrganizationPermissions, NOT via PermissionsController.
	// They are held as full paths, e.g. "/OrganizationManagement/Members/View";
	// their ids repeat across the tree (View, Edit), so they are asked for by full path only.
	function hasPermission(permissionId) {
		if (!permissionId || permissionId === "")
			return false
		if (stateManager.isNewTenant || stateManager.isCreator || stateManager.isOwner || stateManager.isAdmin)
			return true

		return PermissionsController.hasPermission(stateManager.__currentUserOrgPerms, permissionId)
	}

	function hasAnyPermission(permissionIds) {
		if (!permissionIds || permissionIds.length === 0)
			return false
		for (var i = 0; i < permissionIds.length; i++) {
			if (stateManager.hasPermission(permissionIds[i]))
				return true
		}
		return false
	}

	function displayNameOrId(name, id) {
		return name ? name : id
	}

	function formatInvitationInfo(invitedByName, expiresAt) {
		var byPart = invitedByName ? qsTr("by %1").arg(invitedByName) : ""
		var expPart = expiresAt ? qsTr("expires %1").arg(Functions.dateText(expiresAt)) : ""
		return byPart && expPart ? byPart + " · " + expPart : byPart + expPart
	}

	function isInvitationExpired(expiresAt) {
		if (!expiresAt)
			return false
		var expDate = new Date(expiresAt)
		if (isNaN(expDate.getTime()))
			return false
		return expDate.getTime() < Date.now()
	}
}
