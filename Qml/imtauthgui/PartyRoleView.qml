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
 * the roles of the organization a party in the role is given (its template), and the contracts the template is given in
 * (a saved role of the organization only). The permissions given by the template follow it and the roles it gives:
 * a change of either changes them in every contract. A system role and a role of another organization are shown read only.
 * The form of PartyRoleDialog.
 */
Item {
	id: roleView

	property string tenantId: ""
	// The role edited, null for a new one
	property var role: null
	// ContractsApiClient
	property var contractsApiClient: null
	property bool canEdit: false
	// The organization may give its permissions to the parties of its contracts
	property bool canGive: false
	// The user may create roles of the organization: the template offers to create one
	property bool canCreateOrganizationRoles: false

	// A new role of the organization is to be created; the role of the parties is left for it
	signal organizationRoleCreationRequested()

	readonly property bool isNew: roleView.role === null
	readonly property bool isEditable: roleView.canEdit && (roleView.isNew || (!roleView.role.isSystem && roleView.role.ownerTenantId === roleView.tenantId))
	readonly property bool isArchived: roleView.role !== null && roleView.role.isArchived === true
	// An archived role is restored before it is changed
	readonly property bool isChangeable: roleView.isEditable && !roleView.isArchived

	// The working copy: the fields of PartyRoleInput but the template
	property var roleData: ({})
	// The template of the form, saved or not: the roles of the organization it gives
	property var grantedRoleIds: []
	property bool isTemplateAutoGiven: false
	readonly property var savedGrantedRoleIds: roleView.role !== null ? (roleView.role.grantedRoleIds || []) : []
	// What the saved template gives, computed by the server from its roles
	readonly property var savedTemplatePermissionIds: roleView.role !== null ? (roleView.role.templatePermissionIds || []) : []
	// The template of the form differs from the saved one: the contracts get the saved one
	readonly property bool isTemplateChanged: roleView.grantedRoleIds.slice().sort().join("\n") !== roleView.savedGrantedRoleIds.slice().sort().join("\n")

	// Shown only when the role cannot be changed
	readonly property string hintText: !roleView.isEditable
		? (roleView.role && roleView.role.isSystem ? qsTr("System role, read only") : qsTr("Read only"))
		: roleView.isArchived ? qsTr("Archived. Restore the role to change it") : ""

	Component.onCompleted: {
		roleView.fill()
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
		roleView.grantedRoleIds = role ? (role.grantedRoleIds || []).slice() : []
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

	// The roles of the organization are read once, when the template is the current page: a system role,
	// without the template, does not read them
	property bool __isGrantableRequested: false

	function __requestGrantableRoles() {
		if (!roleView.isTemplatePageShown || roleView.__isGrantableRequested || !roleView.contractsApiClient)
			return
		if (multiPageView.currentIndex < 0 || multiPageView.currentIndex !== multiPageView.getIndexById("Template"))
			return
		roleView.__isGrantableRequested = true
		roleView.contractsApiClient.fetchGrantableRoles(roleView.tenantId)
	}

	Connections {
		target: multiPageView

		function onCurrentIndexChanged() {
			roleView.__requestGrantableRoles()
		}
	}

	// Opens the page Roles to give, e.g. from the page Contracts when no roles are given
	function openTemplatePage() {
		multiPageView.activatePage(multiPageView.getIndexById("Template"))
	}

	// The role of the parties is left for the new role of the organization: the roles chosen and not saved are lost
	function requestOrganizationRoleCreation() {
		if (!roleView.isTemplateChanged) {
			roleView.organizationRoleCreationRequested()
			return
		}
		ModalDialogManager.showConfirmationDialog(qsTr("Create a role"),
												  qsTr("The roles to give are not saved. Leave this role and lose them?"),
												  function(result) {
													  if (result === Enums.yes)
														  roleView.organizationRoleCreationRequested()
												  })
	}

	// The template is chosen in an own role of the organization only: a system role or another one has nothing to show
	readonly property bool isTemplatePageShown: roleView.isEditable
	// The contracts the template is given in: a saved role of the organization only
	readonly property bool isContractsPageShown: !roleView.isNew && roleView.isEditable && !roleView.isArchived && roleView.canGive

	onIsTemplatePageShownChanged: {
		roleView.__updateOptionalPages()
	}

	onIsContractsPageShownChanged: {
		roleView.__updateOptionalPages()
	}

	// MultiPageView appends pages only: the optional ones are added again in their order when one of them changes
	function __updateOptionalPages() {
		var hasTemplate = multiPageView.getIndexById("Template") >= 0
		var hasContracts = multiPageView.getIndexById("Contracts") >= 0
		if (hasTemplate === roleView.isTemplatePageShown && hasContracts === roleView.isContractsPageShown)
			return
		if (hasContracts)
			multiPageView.removePage("Contracts")
		if (hasTemplate)
			multiPageView.removePage("Template")
		if (roleView.isTemplatePageShown)
			multiPageView.addPage("Template", qsTr("Roles to give"), templatePageComp, "Icons/Key")
		if (roleView.isContractsPageShown)
			multiPageView.addPage("Contracts", qsTr("Contracts"), contractsPageComp, "Icons/Assignment")
		// A removed page rebuilds the pages: the current one is shown again
		var current = Math.max(0, Math.min(multiPageView.currentIndex, multiPageView.pagesModel.count - 1))
		multiPageView.currentIndex = -1
		multiPageView.activatePage(current)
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
			"grantedRoleIds": roleView.grantedRoleIds,
			"isTemplateAutoGiven": roleView.isTemplateAutoGiven && roleView.grantedRoleIds.length > 0})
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
		anchors.topMargin: Style.marginM
		anchors.left: parent.left
		anchors.leftMargin: Style.marginXL
		anchors.right: parent.right
		anchors.rightMargin: Style.marginXL

		visible: roleView.hintText !== ""
		elide: Text.ElideRight
		text: roleView.hintText
		font.pixelSize: Style.fontSizeS
		color: Style.inactiveTextColor
	}

	MultiPageView {
		id: multiPageView

		anchors.top: hintLabel.visible ? hintLabel.bottom : parent.top
		anchors.topMargin: hintLabel.visible ? Style.marginM : 0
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
			roleView.__updateOptionalPages()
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
										 : qsTr("Turn on at least one of them")
							descriptionColor: partySwitch.checked || linkSwitch.checked ? Style.inactiveTextColor : Style.errorTextColor
							readOnly: !roleView.isChangeable
						}

						ClearableComboBoxElementView {
							id: pairedCB
							name: qsTr("Paired role")
							description: qsTr("The other side of a link, e.g. Customer for Supplier")
							model: pairedModel
							changeable: roleView.isChangeable
						}
					}
				}
			}
		}
	}

	// --- Roles to give: the roles of the organization a party in the role is given ---
	Component {
		id: templatePageComp

		PartyRoleTemplatePage {
			roleView: roleView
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
