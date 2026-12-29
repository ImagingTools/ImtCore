// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtcolgui 1.0
import imtauthgui 1.0

/**
 * PartyRoleTemplatePage
 *
 * The roles of the organization a party in a role of the parties is given (its template), a page of PartyRoleView,
 * listed like the roles of the organization: a search box with the commands on its line and SimpleCollectionTable.
 * "Add roles" offers the other roles of the organization in a popup, and a new role is created from there when
 * the user may create roles. A system role is given the same way: every organization chooses its own roles for it.
 * The page reads the roles of the organization itself when it is created; a failed reading is shown with a retry.
 * A party receives the permissions of the roles, of their included roles too,
 * the organization may give in a contract; the others stay out and are counted in their row.
 * The permissions given follow the roles: a change of a role reaches every contract.
 */
Item {
	id: templatePage

	anchors.fill: parent

	// PartyRoleView
	property var roleView: null

	readonly property var __client: templatePage.roleView ? templatePage.roleView.contractsApiClient : null
	readonly property bool __isChangeable: templatePage.roleView ? templatePage.roleView.isTemplateChangeable : false
	readonly property int __selectedCount: rolesTable.selectionManager ? rolesTable.selectionManager.selectedIds.length : 0
	readonly property bool __isOfOtherProduct: templatePage.roleView ? templatePage.roleView.isTemplateOfOtherProduct : false

	property bool __isLoading: true
	property bool __isRequested: false
	property string __errorText: ""
	property string __filterText: ""
	property var __rows: []
	// What the roles give, and what of them stays out
	property int __givenCount: 0
	property int __excludedCount: 0

	Component.onCompleted: {
		templatePage.__requestRoles()
	}

	onRoleViewChanged: {
		templatePage.updateGui()
		templatePage.__requestRoles()
	}

	function updateGui() {
		if (!templatePage.roleView)
			return
		autoGivenSwitch.checked = templatePage.roleView.isTemplateAutoGiven
		templatePage.__fillRows()
	}

	function updateModel() {
		if (templatePage.roleView)
			templatePage.roleView.isTemplateAutoGiven = autoGivenSwitch.checked
	}

	// The roles of the organization are read once for the page, again on a retry
	function __requestRoles() {
		if (!templatePage.roleView || !templatePage.__client || templatePage.__isRequested)
			return
		templatePage.__isRequested = true
		templatePage.__isLoading = true
		templatePage.__errorText = ""
		templatePage.__client.fetchGrantableRoles(templatePage.roleView.tenantId)
	}

	function __grantableRole(roleId) {
		var roles = templatePage.__client ? (templatePage.__client.grantableRoles || []) : []
		for (var i = 0; i < roles.length; i++) {
			if (roles[i].roleId === roleId)
				return roles[i]
		}
		return null
	}

	// The roles given, a role removed or of another product too: it is shown to be taken out
	function __fillRows() {
		if (!templatePage.roleView)
			return
		var grantedRoleIds = templatePage.roleView.grantedRoleIds
		var text = templatePage.__filterText.toLowerCase()
		var given = {}
		var excluded = {}
		var rows = []
		for (var i = 0; i < grantedRoleIds.length; i++) {
			var role = templatePage.__grantableRole(grantedRoleIds[i])
			var permissionIds = role ? (role.permissionIds || []) : []
			var excludedPermissionIds = role ? (role.excludedPermissionIds || []) : []
			for (var p = 0; p < permissionIds.length; p++)
				given[permissionIds[p]] = true
			for (var e = 0; e < excludedPermissionIds.length; e++)
				excluded[excludedPermissionIds[e]] = true

			// A role of the saved template of another product is not read here
			var isOfOtherProduct = !role && templatePage.__isOfOtherProduct && templatePage.roleView.savedGrantedRoleIds.indexOf(grantedRoleIds[i]) >= 0
			var name = role ? (role.name || role.roleId) : isOfOtherProduct ? qsTr("A role in %1").arg(templatePage.roleView.templateProductId) : grantedRoleIds[i]
			var description = role ? (role.description || "") : ""
			if (text !== "" && name.toLowerCase().indexOf(text) < 0 && description.toLowerCase().indexOf(text) < 0)
				continue
			rows.push({"id": grantedRoleIds[i],
					   "name": name,
					   "description": description,
					   "permissions": role ? String(permissionIds.length) : isOfOtherProduct ? qsTr("Given in %1").arg(templatePage.roleView.templateProductId) : qsTr("Not available"),
					   "excluded": excludedPermissionIds.length > 0 ? String(excludedPermissionIds.length) : ""})
		}
		templatePage.__rows = rows
		templatePage.__givenCount = Object.keys(given).length
		templatePage.__excludedCount = Object.keys(excluded).length
	}

	// SimpleCollectionTable takes the rows as they are
	function createRow(item) {
		return item
	}

	function addRoles(roleIds) {
		var grantedRoleIds = templatePage.roleView.grantedRoleIds.slice()
		for (var i = 0; i < roleIds.length; i++) {
			if (grantedRoleIds.indexOf(roleIds[i]) < 0)
				grantedRoleIds.push(roleIds[i])
		}
		templatePage.roleView.grantedRoleIds = grantedRoleIds
		templatePage.__fillRows()
	}

	function removeRoles(roleIds) {
		var grantedRoleIds = []
		for (var i = 0; i < templatePage.roleView.grantedRoleIds.length; i++) {
			if (roleIds.indexOf(templatePage.roleView.grantedRoleIds[i]) < 0)
				grantedRoleIds.push(templatePage.roleView.grantedRoleIds[i])
		}
		templatePage.roleView.grantedRoleIds = grantedRoleIds
		templatePage.__fillRows()
	}

	// The roles of the organization not given yet, as the popup takes them
	function __availableItems() {
		var roles = templatePage.__client ? (templatePage.__client.grantableRoles || []) : []
		var items = []
		for (var i = 0; i < roles.length; i++) {
			if (templatePage.roleView.grantedRoleIds.indexOf(roles[i].roleId) >= 0)
				continue
			items.push({"id": roles[i].roleId, "title": roles[i].name || roles[i].roleId, "description": roles[i].description || ""})
		}
		return items
	}

	function openAddRoles() {
		availableRolesProvider.clearSelection()
		availableRolesProvider.sourceItems = templatePage.__availableItems()
		var point = addRolesCommand.mapToItem(null, 0, addRolesCommand.height)
		ModalDialogManager.openDialog(addRolesPopupComp, {"x": point.x, "y": point.y})
	}

	ArrayFilterableSelectDataProvider {
		id: availableRolesProvider
		multiSelect: true
	}

	Connections {
		target: templatePage.__client

		function onGrantableRolesReceived() {
			templatePage.__isLoading = false
			templatePage.__errorText = ""
			templatePage.__fillRows()
		}

		function onGrantableRolesFailed(message) {
			templatePage.__isLoading = false
			templatePage.__errorText = message !== "" ? message : qsTr("The roles of your organization could not be read")
		}
	}

	// One line above the roles: giving by itself and what the roles give
	Item {
		id: templateHeader

		anchors.top: parent.top
		anchors.topMargin: Style.marginL
		anchors.left: parent.left
		anchors.leftMargin: Style.marginL
		anchors.right: parent.right
		anchors.rightMargin: Style.marginL

		height: Style.controlHeightM

		SwitchCustom {
			id: autoGivenSwitch

			anchors.left: parent.left
			anchors.verticalCenter: parent.verticalCenter

			height: Style.controlHeightS
			text: qsTr("Give automatically when a contract is signed")
			tooltipText: qsTr("A party in this role receives these roles when your organization signs a contract. Changes of the roles reach every contract they were given in.")
			readOnly: !templatePage.__isChangeable || templatePage.roleView.grantedRoleIds.length === 0

			onCheckedChanged: {
				if (templatePage.roleView)
					templatePage.roleView.isTemplateAutoGiven = autoGivenSwitch.checked
			}
		}

		BaseText {
			anchors.right: parent.right
			anchors.verticalCenter: parent.verticalCenter

			text: templatePage.__isOfOtherProduct ? qsTr("Given in the contracts of %1").arg(templatePage.roleView.templateProductId)
				  : templatePage.__excludedCount > 0 && templatePage.__givenCount === 1
				  ? qsTr("Gives 1 permission, %1 stay out").arg(templatePage.__excludedCount)
				  : templatePage.__excludedCount > 0
				  ? qsTr("Gives %1 permissions, %2 stay out").arg(templatePage.__givenCount).arg(templatePage.__excludedCount)
				  : templatePage.__givenCount === 1 ? qsTr("Gives 1 permission")
				  : qsTr("Gives %1 permissions").arg(templatePage.__givenCount)
			font.pixelSize: Style.fontSizeS
			color: Style.inactiveTextColor
		}
	}

	// The roles chosen give nothing in a contract: the organization has none of their permissions to give
	readonly property bool __givesNothing: !templatePage.__isLoading && templatePage.__errorText === "" && templatePage.__filterText === ""
		&& templatePage.__rows.length > 0 && templatePage.__givenCount === 0 && !templatePage.__isOfOtherProduct
	// Why the roles cannot be chosen, the template of another product, or a template giving nothing
	readonly property string __noteText: templatePage.__isOfOtherProduct
		? qsTr("This role gives roles of your organization in %1. Roles chosen here are given in this product instead, and what the role gave in %1 is taken back.").arg(templatePage.roleView ? templatePage.roleView.templateProductId : "")
		: templatePage.__givesNothing
		? qsTr("These roles give nothing in contracts: your organization may not give any of their permissions (page Available permissions).")
		: !templatePage.__isChangeable && templatePage.roleView && !templatePage.roleView.isArchived
		? qsTr("Only the members who give permissions in contracts choose the roles to give.")
		: ""

	BaseText {
		id: templateNote

		anchors.top: templateHeader.bottom
		anchors.left: parent.left
		anchors.leftMargin: Style.marginL
		anchors.right: parent.right
		anchors.rightMargin: Style.marginL

		visible: templatePage.__noteText !== ""
		height: templateNote.visible ? templateNote.implicitHeight : 0
		wrapMode: Text.WordWrap
		font.pixelSize: Style.fontSizeS
		color: templatePage.__isOfOtherProduct || templatePage.__givesNothing ? Style.errorTextColor : Style.inactiveTextColor
		text: templatePage.__noteText
	}

	SimpleCollectionTable {
		id: rolesTable

		anchors.top: templateNote.bottom
		anchors.left: parent.left
		anchors.leftMargin: Style.marginL
		anchors.right: parent.right
		anchors.rightMargin: Style.marginL
		anchors.bottom: parent.bottom

		horizontalMargin: 0
		maximumWidth: rolesTable.width
		filterPlaceholder: qsTr("Filter the roles...")
		filterRightInset: commandsRow.width + Style.marginL
		selectionEnabled: templatePage.__isChangeable
		actionHandler: templatePage
		model: templatePage.__rows
		columnIds: ["name", "description", "permissions", "excluded"]
		columnNames: [qsTr("Role"), qsTr("Description"), qsTr("Permissions"), qsTr("Not given in contracts")]
		emptyText: rolesTable.filterText !== "" ? qsTr("No roles match the filter") : qsTr("No roles are given yet. Add roles of your organization.")
		initialLoading: templatePage.__isLoading
		errorMessage: templatePage.__errorText

		onRetryRequested: {
			templatePage.__isRequested = false
			templatePage.__requestRoles()
		}

		onFilterChanged: {
			templatePage.__filterText = text
			templatePage.__fillRows()
		}
	}

	// The commands on the line of the search box, like SimpleCollectionPage
	Row {
		id: commandsRow

		anchors.top: rolesTable.top
		anchors.topMargin: Style.marginM
		anchors.right: rolesTable.right
		height: Style.controlHeightM
		spacing: Style.marginL
		visible: templatePage.__isChangeable

		Text {
			id: removeCommand

			anchors.verticalCenter: parent.verticalCenter
			text: qsTr("Remove")
			font.pixelSize: Style.fontSizeM
			font.bold: true
			color: templatePage.__selectedCount > 0 ? Style.errorColor : Style.inactiveTextColor
			opacity: templatePage.__selectedCount > 0 ? 1.0 : 0.5

			ClickArea {
				anchors.fill: parent
				anchors.margins: -Style.spacingXS
				enabled: templatePage.__selectedCount > 0
				onClicked: {
					templatePage.removeRoles(rolesTable.selectionManager.selectedIds.slice())
				}
			}
		}

		Text {
			id: addRolesCommand

			anchors.verticalCenter: parent.verticalCenter
			text: qsTr("+ Add roles")
			font.pixelSize: Style.fontSizeM
			font.bold: true
			color: Style.linkColor

			ClickArea {
				anchors.fill: parent
				anchors.margins: -Style.spacingXS
				onClicked: {
					templatePage.openAddRoles()
				}
			}
		}
	}

	// --- The roles of the organization to add ---
	Component {
		id: addRolesPopupComp

		FilterableSelectPopup {
			id: addRolesPopup

			dataProvider: availableRolesProvider
			itemWidth: Style.sizeHintXS
			showCheckBox: true
			filterPlaceholder: qsTr("Type or choose a role")
			emptyText: qsTr("No other roles of your organization in this product")

			// The roles ticked in the popup; they are added only on the button Add
			property var newSelection: []

			footerComponent: Component {
				Item {
					height: addButton.height

					// The keyboard of the popup reaches the button Add after the list
					property Item keyboardItem: addButton

					Text {
						id: createRoleLink

						anchors.left: parent.left
						anchors.verticalCenter: parent.verticalCenter
						visible: templatePage.roleView.canCreateOrganizationRoles
						text: qsTr("Create a role")
						font.pixelSize: Style.fontSizeM
						color: Style.linkColor

						ClickArea {
							anchors.fill: parent
							anchors.margins: -Style.spacingXS
							onClicked: {
								addRolesPopup.closePopup()
								templatePage.roleView.requestOrganizationRoleCreation()
							}
						}
					}

					Button {
						id: addButton

						anchors.right: parent.right
						text: qsTr("Add (%1)").arg(addRolesPopup.newSelection.length)
						variant: "primary"
						enabled: addRolesPopup.newSelection.length > 0
						onClicked: {
							templatePage.addRoles(addRolesPopup.newSelection)
							addRolesPopup.closePopup()
						}
					}
				}
			}

			onSelectionChanged: {
				addRolesPopup.newSelection = selectedIds.slice()
			}
		}
	}
}
