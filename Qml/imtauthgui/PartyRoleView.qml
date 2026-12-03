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
 * The editor of a role of the parties. Its parts are the pages of a MultiPageView: what the role is,
 * the template of permissions the organization gives a party in the role, and the contracts the template is given in
 * (a saved role of the organization only). The permissions given by the template follow it: a change of the template
 * changes them in every contract. A system role and a role of another organization are shown read only.
 * The form of PartyRoleDialog.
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

	readonly property bool isNew: roleView.role === null
	readonly property bool isEditable: roleView.canEdit && (roleView.isNew || (!roleView.role.isSystem && roleView.role.ownerTenantId === roleView.tenantId))
	readonly property bool isArchived: roleView.role !== null && roleView.role.isArchived === true
	// An archived role is restored before it is changed
	readonly property bool isChangeable: roleView.isEditable && !roleView.isArchived

	// The working copy: the fields of PartyRoleInput but the template
	property var roleData: ({})
	// The template of the form, saved or not
	property var templatePermissionIds: []
	property bool isTemplateAutoGiven: false
	readonly property var savedTemplatePermissionIds: roleView.role !== null ? (roleView.role.templatePermissionIds || []) : []
	// The template of the form differs from the saved one: the contracts get the saved one
	readonly property bool isTemplateChanged: roleView.templatePermissionIds.slice().sort().join("\n") !== roleView.savedTemplatePermissionIds.slice().sort().join("\n")

	readonly property string hintText: !roleView.isEditable
		? (roleView.role && roleView.role.isSystem
		   ? qsTr("A system role is the same for every organization and is read only. Create your own role if you need another one.")
		   : qsTr("You can read the role but not change it."))
		: roleView.isArchived
		  ? qsTr("The role is archived: the contracts keep it, new contracts are not offered it. Restore it to use it again.")
		  : qsTr("A role names what an organization is in a contract, e.g. Subscriber. Its template of permissions is given to the parties in the role at once, and every change of it reaches them.")

	Component.onCompleted: {
		roleView.fill()
		if (roleView.tenantApiClient)
			roleView.tenantApiClient.fetchAllPermissions()
	}

	// A dialog gives the role after the form is created
	onRoleChanged: {
		roleView.fill()
		roleView.__updatePagesGui()
	}

	function fill() {
		var role = roleView.role
		roleView.roleData = {"roleId": role ? role.roleId : "", "name": role ? (role.name || "") : "", "description": role ? (role.description || "") : "",
							 "isPartyRole": role ? role.isPartyRole === true : true, "isLinkRole": role ? role.isLinkRole === true : true,
							 "pairedRoleId": role ? (role.pairedRoleId || "") : ""}
		roleView.templatePermissionIds = role ? (role.templatePermissionIds || []).slice() : []
		roleView.isTemplateAutoGiven = role ? role.isTemplateAutoGiven === true : false
	}

	// The roles that can be the other side of a link of this one, the role itself for a symmetric one
	function pairedRoles() {
		var result = []
		var roles = roleView.contractsApiClient ? roleView.contractsApiClient.partyRoles : []
		var pairedRoleId = roleView.roleData.pairedRoleId || ""
		for (var i = 0; i < roles.length; i++) {
			if (roles[i].isArchived && roles[i].roleId !== pairedRoleId)
				continue
			result.push({"roleId": roles[i].roleId, "name": roles[i].name})
		}
		return result
	}

	// The permissions of the product the organization holds, as PermissionsTableView.rebuildFromFlatArray takes them
	function ownPermissionGroups() {
		return ContractTexts.scopedPermissionGroups(roleView.tenantApiClient ? (roleView.tenantApiClient.allPermissions || []) : [], roleView.scopeIds)
	}

	function __updatePagesGui() {
		for (var i = 0; i < multiPageView.pagesModel.count; i++) {
			var page = multiPageView.getPageByIndex(i)
			if (page && typeof page.updateGui === "function")
				page.updateGui()
		}
	}

	function __updateFromPages() {
		for (var i = 0; i < multiPageView.pagesModel.count; i++) {
			var page = multiPageView.getPageByIndex(i)
			if (page && typeof page.updateModel === "function")
				page.updateModel()
		}
	}

	// The contracts the template is given in: a saved role of the organization only
	readonly property bool isContractsPageShown: !roleView.isNew && roleView.isEditable && !roleView.isArchived && roleView.canGive

	onIsContractsPageShownChanged: {
		roleView.__updateContractsPage()
	}

	function __updateContractsPage() {
		var index = multiPageView.getIndexById("Contracts")
		if (roleView.isContractsPageShown && index < 0)
			multiPageView.addPage("Contracts", qsTr("Contracts"), contractsPageComp, "Icons/Assignment")
		else if (!roleView.isContractsPageShown && index >= 0)
			multiPageView.removePage("Contracts")
	}

	// Sends the role; false, with the errors shown, when the form is not valid
	function save() {
		if (!roleView.contractsApiClient || !roleView.isChangeable)
			return false
		roleView.__updateFromPages()
		var generalIndex = multiPageView.getIndexById("General")
		if (!roleView.roleData.name || roleView.roleData.name.trim() === "") {
			multiPageView.activatePage(generalIndex)
			var generalPage = multiPageView.getPageById("General")
			if (generalPage)
				generalPage.revealErrors()
			return false
		}
		if (!roleView.roleData.isPartyRole && !roleView.roleData.isLinkRole) {
			multiPageView.activatePage(generalIndex)
			PopupManager.addWarningMessage(qsTr("A role is used for a party, in a link or both: turn one of them on"), true)
			return false
		}
		roleView.contractsApiClient.savePartyRole(roleView.tenantId, {
			"roleId": roleView.roleData.roleId,
			"name": roleView.roleData.name.trim(),
			"description": (roleView.roleData.description || "").trim(),
			"isPartyRole": roleView.roleData.isPartyRole,
			"isLinkRole": roleView.roleData.isLinkRole,
			"pairedRoleId": roleView.roleData.pairedRoleId || "",
			// The template is of the product of the request
			"templateProductId": "",
			"templatePermissionIds": roleView.templatePermissionIds,
			"isTemplateAutoGiven": roleView.isTemplateAutoGiven && roleView.templatePermissionIds.length > 0})
		return true
	}

	Connections {
		target: roleView.contractsApiClient

		function onPartyRolesReceived() {
			var generalPage = multiPageView.getPageById("General")
			if (generalPage)
				generalPage.updatePairedRoles()
		}
	}

	BaseText {
		id: hintLabel

		anchors.top: parent.top
		anchors.topMargin: Style.marginL
		anchors.left: parent.left
		anchors.leftMargin: Style.marginXL
		anchors.right: parent.right
		anchors.rightMargin: Style.marginXL

		wrapMode: Text.WordWrap
		text: roleView.hintText
		font.pixelSize: Style.fontSizeS
		color: Style.inactiveTextColor
	}

	MultiPageView {
		id: multiPageView

		anchors.top: hintLabel.bottom
		anchors.topMargin: Style.marginM
		anchors.left: parent.left
		anchors.right: parent.right
		anchors.bottom: parent.bottom

		panelWidth: Style.sizeHintXXS

		onPageLoaded: {
			if (pageItem && typeof pageItem.updateGui === "function")
				pageItem.updateGui()
		}

		Component.onCompleted: {
			multiPageView.addPage("General", qsTr("General"), generalPageComp, "Icons/Settings")
			multiPageView.addPage("Template", qsTr("Template of permissions"), templatePageComp, "Icons/Key")
			roleView.__updateContractsPage()
			multiPageView.activatePage(0)
		}
	}

	// --- General ---
	Component {
		id: generalPageComp

		Item {
			id: generalPage

			anchors.fill: parent

			function revealErrors() {
				nameInput.revealError()
			}

			function updatePairedRoles() {
				pairedCB.currentIndex = pairedModel.fill(roleView.pairedRoles(), "roleId", "name", roleView.roleData.pairedRoleId || "")
			}

			function updateGui() {
				nameInput.text = roleView.roleData.name || ""
				descriptionInput.text = roleView.roleData.description || ""
				partySwitch.checked = roleView.roleData.isPartyRole === true
				linkSwitch.checked = roleView.roleData.isLinkRole === true
				generalPage.updatePairedRoles()
			}

			function updateModel() {
				roleView.roleData.name = nameInput.text
				roleView.roleData.description = descriptionInput.text
				roleView.roleData.isPartyRole = partySwitch.checked
				roleView.roleData.isLinkRole = linkSwitch.checked
				roleView.roleData.pairedRoleId = pairedModel.idAt(pairedCB.currentIndex)
			}

			ChoiceModel {
				id: pairedModel
			}

			RegularExpressionValidator {
				id: nameValidator
				regularExpression: /^(?!\s*$).+/
			}

			CustomScrollbar {
				z: generalFlickable.z + 1
				anchors.right: parent.right
				anchors.top: generalFlickable.top
				anchors.bottom: generalFlickable.bottom
				secondSize: Style.marginM
				targetItem: generalFlickable
			}

			Flickable {
				id: generalFlickable

				anchors.fill: parent
				anchors.margins: Style.marginXL
				contentHeight: generalColumn.height
				boundsBehavior: Flickable.StopAtBounds
				clip: true

				Column {
					id: generalColumn

					width: Math.min(generalFlickable.width - Style.marginM, Style.contentWidthMax)
					spacing: Style.marginL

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
							placeHolderText: qsTr("e.g. Subscriber")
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
				}
			}
		}
	}

	// --- Template of permissions ---
	Component {
		id: templatePageComp

		Item {
			id: templatePage

			anchors.fill: parent

			function updateGui() {
				autoGivenSwitch.checked = roleView.isTemplateAutoGiven
				templateView.rebuildFromFlatArray(roleView.ownPermissionGroups())
				templateView.applySelection(roleView.templatePermissionIds)
			}

			function updateModel() {
				roleView.isTemplateAutoGiven = autoGivenSwitch.checked
			}

			Connections {
				target: roleView.tenantApiClient

				function onAllPermissionsReceived() {
					templatePage.updateGui()
				}
			}

			Column {
				id: templateHeader

				anchors.top: parent.top
				anchors.topMargin: Style.marginXL
				anchors.left: parent.left
				anchors.leftMargin: Style.marginXL
				anchors.right: parent.right
				anchors.rightMargin: Style.marginXL

				spacing: Style.marginL

				BaseText {
					width: parent.width
					wrapMode: Text.WordWrap
					text: qsTr("The permissions your organization gives a party in this role, e.g. the same ones to every subscriber. The permissions given by the template follow it: a change here changes them in every contract the template was given in.")
					font.pixelSize: Style.fontSizeS
					color: Style.inactiveTextColor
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

						onCheckedChanged: {
							roleView.isTemplateAutoGiven = autoGivenSwitch.checked
						}
					}
				}
			}

			PermissionsTableView {
				id: templateView

				anchors.top: templateHeader.bottom
				anchors.topMargin: Style.marginM
				anchors.left: parent.left
				anchors.leftMargin: Style.marginXL
				anchors.right: parent.right
				anchors.rightMargin: Style.marginXL
				anchors.bottom: parent.bottom
				anchors.bottomMargin: Style.marginXL

				showDetails: false
				readOnly: !roleView.isChangeable
				emptyText: qsTr("Your organization holds no permissions to give. They are chosen on the page Available permissions.")

				onSelectionChanged: {
					if (!templateView.readOnly)
						roleView.templatePermissionIds = templateView.getCheckedIds(false)
				}
			}
		}
	}

	// --- The contracts the template is given in ---
	Component {
		id: contractsPageComp

		PartyRoleContractsPage {
			roleView: roleView
		}
	}
}
