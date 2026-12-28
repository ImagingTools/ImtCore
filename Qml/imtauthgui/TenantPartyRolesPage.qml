// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtdocgui 1.0
import imtauthgui 1.0

/**
 * TenantPartyRolesPage
 *
 * The roles of the parties the contracts of the organization use: the system ones, given to every organization
 * and read only, and its own. A row opens the role in PartyRoleDialog. A role in use is archived, not removed:
 * the contracts keep it.
 */
SimpleCollectionPage {
	id: rolesPage

	entityName: qsTr("Role")
	entityNamePlural: qsTr("Roles of the parties")
	createButtonText: qsTr("New role")
	descriptionText: qsTr("The roles an organization has in a contract and towards another party. The system roles are given to every organization.")
	emptyText: rolesPage.filterText !== "" ? qsTr("No roles match the filter") : qsTr("No roles yet.")
	deleteSingleTitle: qsTr("Archive role")
	deleteMultipleTitle: qsTr("Archive roles")

	// ContractsApiClient
	property var contractsApiClient: null

	// A role of the parties asks for a new role of the organization, created on the page Roles
	signal organizationRoleCreationRequested(string partyRoleId, var knownRoleIds)

	// Opens a role of the parties with the roles of the organization created since knownRoleIds added to its roles to give
	function openRoleWithNewRoles(partyRoleId, knownRoleIds) {
		var row = rolesPage.__findItemById(partyRoleId)
		rolesPage.openEditorDialog({"itemId": partyRoleId, "rolesKnownBefore": knownRoleIds}, row ? (row.title || row.id) : rolesPage.entityName)
	}

	readonly property string __tenantId: rolesPage.model && rolesPage.model.m_id ? String(rolesPage.model.m_id) : ""
	readonly property bool __canEditRoles: rolesPage.stateManager ? rolesPage.stateManager.canEditPartyRoles : false

	createPermissionIds: ["/OrganizationManagement/PartyRoles/Edit"]
	editPermissionIds: ["/OrganizationManagement/Contracts/View", "/OrganizationManagement/PartyRoles/Edit"]
	deletePermissionIds: ["/OrganizationManagement/PartyRoles/Edit"]

	columnIds: ["name", "kind", "pairedRole", "origin", "given", "state"]
	columnNames: [qsTr("Name"), qsTr("Used for"), qsTr("Paired role"), qsTr("Owner"), qsTr("Roles to give"), qsTr("State")]

	listModel: rolesPage.__rows

	property var __rows: []

	// ViewBase asks it on every model change, a hidden page reads when it is shown
	function updateGui() {
		if (rolesPage.visible)
			Qt.callLater(rolesPage.refresh)
	}

	// The archived roles are listed too: they are restored in the role. The editor of a role is shown over the hidden page
	// and stays open after saving: without the roles read again a new role would be created once more by the next Save
	function refresh() {
		if ((rolesPage.visible || rolesPage.editorOpen) && rolesPage.contractsApiClient && rolesPage.__tenantId !== "")
			rolesPage.contractsApiClient.fetchPartyRoles(rolesPage.__tenantId, true)
	}

	// A page made hidden reads when it is shown
	Component.onCompleted: {
		if (rolesPage.visible)
			Qt.callLater(rolesPage.refresh)
	}

	onVisibleChanged: {
		if (rolesPage.visible)
			Qt.callLater(rolesPage.refresh)
	}

	function __roleById(roleId) {
		var roles = rolesPage.contractsApiClient ? rolesPage.contractsApiClient.partyRoles : []
		for (var i = 0; i < roles.length; i++) {
			if (roles[i].roleId === roleId)
				return roles[i]
		}
		return null
	}

	function __kindText(role) {
		if (role.isPartyRole && role.isLinkRole)
			return qsTr("Party and link")
		return role.isPartyRole ? qsTr("Party") : qsTr("Link")
	}

	// How many roles of the organization a party in the role receives: on signing, or in the contracts of another product
	function __givenText(role) {
		var count = role.grantedRoleIds ? role.grantedRoleIds.length : 0
		if (count === 0)
			return ""
		var text = count === 1 ? qsTr("1 role") : qsTr("%1 roles").arg(count)
		if (role.templateProductId && role.templateProductId !== AuthorizationController.productId)
			return qsTr("%1 in %2").arg(text).arg(role.templateProductId)
		// An archived role is given on signing no more
		return role.isTemplateAutoGiven && !role.isArchived ? qsTr("%1, on signing").arg(text) : text
	}

	function __rowOf(role) {
		var paired = role.pairedRoleId ? rolesPage.__roleById(role.pairedRoleId) : null
		return {"id": role.roleId,
				"title": role.name,
				"name": role.name,
				"kind": rolesPage.__kindText(role),
				"pairedRole": paired ? paired.name : "",
				"origin": role.isSystem ? qsTr("System") : qsTr("Organization"),
				"given": rolesPage.__givenText(role),
				"state": role.isArchived ? qsTr("Archived") : qsTr("In use")}
	}

	// A system role stays: only the own roles of the organization are archived
	function removeItems(ids) {
		if (!rolesPage.contractsApiClient)
			return
		for (var i = 0; i < ids.length; i++) {
			var role = rolesPage.__roleById(ids[i])
			if (role && !role.isSystem && !role.isArchived)
				rolesPage.contractsApiClient.setPartyRoleArchived(rolesPage.__tenantId, role.roleId, true)
		}
	}

	function confirmRemoveItems(ids, itemTitle) {
		var removable = 0
		for (var i = 0; i < ids.length; i++) {
			var role = rolesPage.__roleById(ids[i])
			if (role && !role.isSystem && !role.isArchived)
				removable++
		}
		if (removable === 0) {
			PopupManager.addInfoMessage(qsTr("The system roles stay, and archived roles are archived already. Only the own roles of the organization are archived."), true)
			return
		}
		var message = ids.length === 1 && itemTitle && itemTitle !== ""
			? qsTr("Archive \"%1\"? The contracts using it keep it; it is not offered for new contracts.").arg(itemTitle)
			: qsTr("Archive %1 selected role(s)? The contracts using them keep them; they are not offered for new contracts.").arg(ids.length)
		ModalDialogManager.showConfirmationDialog(rolesPage.deleteSingleTitle, message, function(result) {
			if (result === Enums.yes) {
				rolesPage.removeItems(ids)
				if (rolesPage.selectionManager)
					rolesPage.selectionManager.clear()
			}
		}, true)
	}

	Connections {
		target: rolesPage.contractsApiClient

		function onPartyRolesReceived() {
			var rows = []
			var roles = rolesPage.contractsApiClient.partyRoles || []
			for (var i = 0; i < roles.length; i++)
				rows.push(rolesPage.__rowOf(roles[i]))
			rolesPage.__rows = rows
		}

		function onCatalogItemSaved(catalog, itemId) {
			if (catalog !== "PartyRoles")
				return
			PopupManager.addSuccessMessage(qsTr("The role was saved"), true)
			var sync = rolesPage.contractsApiClient.templateSyncResult
			if (sync && sync.changedAllocationCount > 0)
				PopupManager.addInfoMessage(qsTr("The permissions given by the template changed in %1 contract(s)").arg(sync.changedAllocationCount), true)
			if (sync && sync.failedAllocationMessages.length > 0)
				PopupManager.addWarningMessage(qsTr("The permissions given by the template stayed as they were in:") + "\n" + sync.failedAllocationMessages.join("\n"), true)
			rolesPage.refresh()
		}

		// The editor of a role is shown over the hidden page: the page tells its errors too
		function onCommandFailed(command, errorMessage) {
			if ((rolesPage.visible || rolesPage.editorOpen) && command.indexOf("PartyRole") >= 0)
				PopupManager.addErrorMessage(errorMessage, true)
		}
	}

	// A role opens in place of the list, under the path of the header
	editorDialogInPlace: true
	editorDialogComponent: Component {
		PartyRoleDialog {
			tenantId: rolesPage.__tenantId
			contractsApiClient: rolesPage.contractsApiClient
			canEdit: rolesPage.__canEditRoles
			canGive: rolesPage.stateManager ? rolesPage.stateManager.canGiveContractPermissions : false
			canCreateOrganizationRoles: rolesPage.stateManager ? rolesPage.stateManager.canCreateOrganizationRoles : false

			onOrganizationRoleCreationRequested: {
				rolesPage.organizationRoleCreationRequested(partyRoleId, knownRoleIds)
			}
		}
	}
}
