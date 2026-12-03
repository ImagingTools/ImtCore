// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.15
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtauthgui 1.0

/**
 * PartyRoleView
 *
 * The form of a role of the parties: its name, where it is used and the role of the other side of a link,
 * and the template of permissions the organization gives a party in the role. The permissions given by the template
 * follow it: a change of the template changes them in every contract. A system role and a role of another organization
 * are shown read only. The form of PartyRoleDialog.
 */
Item {
	id: roleView

	property string tenantId: ""
	// The role edited, null for a new one
	property var role: null
	// ContractsApiClient
	property var contractsApiClient: null
	// TenantManagementApiClient: the permissions of the product
	property var tenantApiClient: null
	// The permission scope of the organization: the ids of its Available permissions
	property var scopeIds: []
	property bool canEdit: false
	// The organization may give its permissions to the parties of its contracts
	property bool canGive: false

	signal giveTemplateRequested()

	readonly property bool isNew: roleView.role === null
	readonly property bool isEditable: roleView.canEdit && (roleView.isNew || (!roleView.role.isSystem && roleView.role.ownerTenantId === roleView.tenantId))
	readonly property bool isArchived: roleView.role !== null && roleView.role.isArchived === true
	// An archived role is restored before it is changed
	readonly property bool isChangeable: roleView.isEditable && !roleView.isArchived
	readonly property bool isValid: nameInput.text.trim() !== "" && (partySwitch.checked || linkSwitch.checked)
	readonly property real preferredHeight: formColumn.height + 2 * Style.marginXL
	// The template of the form, saved or not
	property var templatePermissionIds: []
	readonly property bool hasSavedTemplate: roleView.role !== null && (roleView.role.templatePermissionIds || []).length > 0

	Component.onCompleted: {
		roleView.fill()
		if (roleView.tenantApiClient)
			roleView.tenantApiClient.fetchAllPermissions()
	}

	// A dialog gives the role after the form is created
	onRoleChanged: {
		roleView.fill()
	}

	function rebuildTemplate() {
		templateView.rebuildFromFlatArray(ContractTexts.scopedPermissionGroups(roleView.tenantApiClient ? (roleView.tenantApiClient.allPermissions || []) : [],
																			   roleView.scopeIds))
		templateView.applySelection(roleView.templatePermissionIds)
	}

	// The roles that can be the other side of a link of this one, the role itself for a symmetric one
	function pairedRoles() {
		var result = []
		var roles = roleView.contractsApiClient ? roleView.contractsApiClient.partyRoles : []
		var pairedRoleId = roleView.role ? (roleView.role.pairedRoleId || "") : ""
		for (var i = 0; i < roles.length; i++) {
			if (roles[i].isArchived && roles[i].roleId !== pairedRoleId)
				continue
			result.push({"roleId": roles[i].roleId, "name": roles[i].name})
		}
		return result
	}

	function fill() {
		var role = roleView.role
		nameInput.text = role ? (role.name || "") : ""
		descriptionInput.text = role ? (role.description || "") : ""
		partySwitch.checked = role ? role.isPartyRole === true : true
		linkSwitch.checked = role ? role.isLinkRole === true : true
		pairedCB.currentIndex = pairedModel.fill(roleView.pairedRoles(), "roleId", "name", role ? (role.pairedRoleId || "") : "")
		autoGivenSwitch.checked = role ? role.isTemplateAutoGiven === true : false
		roleView.templatePermissionIds = role ? (role.templatePermissionIds || []) : []
		roleView.rebuildTemplate()
	}

	// Sends the role; false, with the errors shown, when the form is not valid
	function save() {
		if (!roleView.contractsApiClient || !roleView.isChangeable)
			return false
		if (!roleView.isValid) {
			nameInput.revealError()
			return false
		}
		var role = roleView.role
		roleView.contractsApiClient.savePartyRole(roleView.tenantId, {
			"roleId": role ? role.roleId : "",
			"name": nameInput.text.trim(),
			"description": descriptionInput.text.trim(),
			"isPartyRole": partySwitch.checked,
			"isLinkRole": linkSwitch.checked,
			"pairedRoleId": pairedModel.idAt(pairedCB.currentIndex),
			// The template is of the product of the request
			"templateProductId": "",
			"templatePermissionIds": roleView.templatePermissionIds,
			"isTemplateAutoGiven": autoGivenSwitch.checked && roleView.templatePermissionIds.length > 0})
		return true
	}

	Connections {
		target: roleView.tenantApiClient

		function onAllPermissionsReceived() {
			roleView.rebuildTemplate()
		}
	}

	Connections {
		target: roleView.contractsApiClient

		function onPartyRolesReceived() {
			pairedCB.currentIndex = pairedModel.fill(roleView.pairedRoles(), "roleId", "name", pairedModel.idAt(pairedCB.currentIndex))
		}
	}

	ChoiceModel {
		id: pairedModel
	}

	RegularExpressionValidator {
		id: nameValidator
		regularExpression: /^(?!\s*$).+/
	}

	CustomScrollbar {
		z: formFlickable.z + 1
		anchors.right: parent.right
		anchors.top: formFlickable.top
		anchors.bottom: formFlickable.bottom
		secondSize: Style.marginM
		targetItem: formFlickable
	}

	Flickable {
		id: formFlickable

		anchors.fill: parent
		contentHeight: formColumn.height + 2 * Style.marginXL
		boundsBehavior: Flickable.StopAtBounds
		clip: true

		Column {
			id: formColumn

			y: Style.marginXL
			x: Style.marginXL
			width: formFlickable.width - 2 * Style.marginXL

			spacing: Style.marginL

			BaseText {
				width: parent.width
				wrapMode: Text.WordWrap
				text: !roleView.isEditable
					  ? (roleView.role && roleView.role.isSystem
						 ? qsTr("A system role is the same for every organization and is read only. Create your own role if you need another one.")
						 : qsTr("You can read the role but not change it."))
					  : roleView.isArchived
						? qsTr("The role is archived: the contracts keep it, new contracts are not offered it. Restore it to use it again.")
						: qsTr("A role names what an organization is in a contract, e.g. Supplier, or towards the other side of a link, e.g. Customer of a supplier.")
				font.pixelSize: Style.fontSizeS
				color: Style.inactiveTextColor
			}

			GroupElementView {
				width: parent.width

				TextInputElementView {
					id: nameInput
					isRequired: true
					showErrorWhenInvalid: true
					deferErrorUntilEdited: true
					errorText: qsTr("Enter the name of the role")
					textInputValidator: nameValidator
					name: qsTr("Name")
					readOnly: !roleView.isChangeable
					placeHolderText: qsTr("e.g. Distributor")
				}

				TextInputElementView {
					id: descriptionInput
					name: qsTr("Description")
					readOnly: !roleView.isChangeable
					placeHolderText: qsTr("Optional")
				}

				SwitchElementView {
					id: partySwitch
					name: qsTr("Role of a party")
					description: qsTr("Offered when a party is added to a contract")
					readOnly: !roleView.isChangeable
				}

				SwitchElementView {
					id: linkSwitch
					name: qsTr("Role in a link")
					description: partySwitch.checked || linkSwitch.checked
								 ? qsTr("Offered for the sides of a link between two parties")
								 : qsTr("A role is used for a party, in a link or both: turn one of them on")
					descriptionColor: partySwitch.checked || linkSwitch.checked ? Style.inactiveTextColor : Style.errorTextColor
					readOnly: !roleView.isChangeable
				}

				ClearableComboBoxElementView {
					id: pairedCB
					name: qsTr("Paired role")
					description: qsTr("The role of the other side of a link, e.g. Customer for Supplier; the role itself for a symmetric one, e.g. Partner")
					model: pairedModel
					changeable: roleView.isChangeable
				}
			}

			BaseText {
				width: parent.width
				wrapMode: Text.WordWrap
				font.bold: true
				text: qsTr("Template of permissions")
			}

			BaseText {
				width: parent.width
				wrapMode: Text.WordWrap
				text: qsTr("The permissions your organization gives a party in this role, e.g. the same ones to every subscriber. The permissions given by the template follow it: a change here changes them in every contract the template was given in.")
				font.pixelSize: Style.fontSizeS
				color: Style.inactiveTextColor
			}

			PermissionsTableView {
				id: templateView
				width: parent.width
				height: Style.sizeHintS
				showDetails: false
				readOnly: !roleView.isChangeable
				emptyText: qsTr("Your organization holds no permissions to give. They are chosen on the page Available permissions.")

				onSelectionChanged: {
					if (!templateView.readOnly)
						roleView.templatePermissionIds = templateView.getCheckedIds(false)
				}
			}

			GroupElementView {
				width: parent.width

				SwitchElementView {
					id: autoGivenSwitch
					name: qsTr("Give by itself")
					description: roleView.templatePermissionIds.length > 0
								 ? qsTr("When your organization signs a contract, a party in this role receives the template without the button Give permissions")
								 : qsTr("Choose the permissions of the template first")
					readOnly: !roleView.isChangeable || roleView.templatePermissionIds.length === 0
				}
			}

			Row {
				spacing: Style.marginM
				visible: roleView.canGive && roleView.hasSavedTemplate && !roleView.isArchived && roleView.isEditable

				Button {
					id: giveButton
					text: qsTr("Give to the parties of contracts...")
					onClicked: {
						roleView.giveTemplateRequested()
					}
				}

				BaseText {
					anchors.verticalCenter: parent.verticalCenter
					text: qsTr("The saved template, to many contracts at once")
					font.pixelSize: Style.fontSizeS
					color: Style.inactiveTextColor
				}
			}
		}
	}
}
