// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.15
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtauthgui 1.0

/**
 * PartyRoleDialog
 *
 * Creates or changes a role of the parties (PartyRoleView, its parts on the pages of a MultiPageView).
 * Save stores the role and keeps the dialog open: a new role then gets its page Contracts, where its template is given.
 * A refused role is shown and can be corrected. An archived role is restored here. Of a system role only the roles
 * it gives are saved: they are the own template of the organization.
 */
Dialog {
	id: roleDialog

	// Up to 1200 px, narrower windows get the dialog at their width less the margins
	width: Math.min(ModalDialogManager.activeView.width - 2 * Style.marginXL, Style.sizeHintXXXL * 1.2)
	title: roleDialog.__role === null ? qsTr("New role") : (roleDialog.__role.name || qsTr("Role"))
	notClosingButtons: Enums.save | Enums.apply

	// The role edited, "" for a new one
	property string itemId: ""
	property string tenantId: ""
	// ContractsApiClient
	property var contractsApiClient: null
	property bool canEdit: false
	property bool canGive: false
	property bool canCreateOrganizationRoles: false
	// The roles of the organization known before one was created for the role: the new ones are added to its roles to give
	property var rolesKnownBefore: []

	// The dialog is closed for a new role of the organization, created on the page Roles; partyRoleId is the role
	// edited, "" for a new one
	signal organizationRoleCreationRequested(string partyRoleId, var knownRoleIds)

	readonly property var __role: roleDialog.__findRole(roleDialog.itemId)
	// Of a system role only the roles to give are saved: by the ones who give the permissions
	readonly property bool __isEditable: roleDialog.canEdit
		&& (roleDialog.__role === null || (roleDialog.__role.isSystem ? roleDialog.canGive : roleDialog.__role.ownerTenantId === roleDialog.tenantId))
	readonly property bool __isArchived: roleDialog.__role !== null && roleDialog.__role.isArchived === true
	property bool __isSaving: false

	function __findRole(roleId) {
		var roles = roleDialog.contractsApiClient ? roleDialog.contractsApiClient.partyRoles : []
		for (var i = 0; i < roles.length; i++) {
			if (roles[i].roleId === roleId)
				return roles[i]
		}
		return null
	}

	// The client also tells the savings of the other roles, such as one archived in the list just before: a new role
	// gets an ID the catalog does not know yet
	function __isOwnSaving(savedRoleId) {
		if (roleDialog.itemId !== "")
			return savedRoleId === roleDialog.itemId
		return savedRoleId !== "" && roleDialog.__findRole(savedRoleId) === null
	}

	// The parameters of openDialog are set after the dialog is created: it is set up when it starts
	onStarted: {
		if (roleDialog.__isEditable && !roleDialog.__isArchived)
			addButton(Enums.save, qsTr("Save"), true, false, "primary")
		if (roleDialog.__isEditable && roleDialog.__isArchived)
			addButton(Enums.apply, qsTr("Restore"), true, false, "primary")
		addButton(Enums.cancel, qsTr("Close"), true)
	}

	onFinished: {
		var content = roleDialog.contentItem
		if (!content || roleDialog.__isSaving)
			return
		// The form tells when the role is sent: a confirmation may come first
		if (buttonId == Enums.save) {
			content.form.save()
		}
		else if (buttonId == Enums.apply && roleDialog.__role) {
			roleDialog.__isSaving = true
			roleDialog.contractsApiClient.setPartyRoleArchived(roleDialog.tenantId, roleDialog.__role.roleId, false)
		}
	}

	Connections {
		target: roleDialog.contractsApiClient

		// A saved role stays open, a new one becomes the role edited; a restored one is closed
		function onCatalogItemSaved(catalog, itemId) {
			if (catalog !== "PartyRoles" || !roleDialog.__isSaving || !roleDialog.__isOwnSaving(itemId))
				return
			roleDialog.__isSaving = false
			if (roleDialog.__isArchived) {
				roleDialog.finished(Enums.close)
				return
			}
			roleDialog.itemId = itemId
			roleDialog.contentItem.form.setSavedRoleId(itemId)
			if (roleDialog.buttons)
				roleDialog.buttons.setButtonState(Enums.save, true)
		}

		function onCommandFailed(command, errorMessage) {
			if (command.indexOf("PartyRole") < 0 || !roleDialog.__isSaving)
				return
			roleDialog.__isSaving = false
			if (roleDialog.buttons)
				roleDialog.buttons.setButtonState(Enums.save, true)
		}
	}

	contentComp: Component {
		Item {
			id: roleContent

			width: roleDialog.width
			// The tree of permissions needs height: the dialog takes the window less its title and buttons
			height: Math.max(Style.sizeHintM, ModalDialogManager.activeView.height - 180)

			property alias form: roleForm

			PartyRoleView {
				id: roleForm

				anchors.fill: parent

				tenantId: roleDialog.tenantId
				role: roleDialog.__role
				contractsApiClient: roleDialog.contractsApiClient
				canEdit: roleDialog.canEdit
				canGive: roleDialog.canGive
				canCreateOrganizationRoles: roleDialog.canCreateOrganizationRoles
				rolesKnownBefore: roleDialog.rolesKnownBefore

				onSaveSent: {
					roleDialog.__isSaving = true
					if (roleDialog.buttons)
						roleDialog.buttons.setButtonState(Enums.save, false)
				}

				onOrganizationRoleCreationRequested: {
					roleDialog.organizationRoleCreationRequested(roleDialog.itemId, knownRoleIds)
					roleDialog.finished(Enums.close)
				}
			}
		}
	}
}