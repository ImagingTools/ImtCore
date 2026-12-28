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
 * (a saved role only). The permissions given by the template follow it and the roles it gives: a change of either
 * changes them in every contract. A system role is the same for every organization: its general part is read only,
 * the roles it gives are the own template of the organization. A role of another organization is shown read only.
 * The form of PartyRoleDialog.
 */
Item {
	id: partyRoleView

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

	// The roles of the organization known before a role was created for this one: the roles read next that are not
	// among them are added to the roles to give, to be saved. Empty: nothing is added.
	property var rolesKnownBefore: []

	// A new role of the organization is to be created; the role of the parties is left for it.
	// knownRoleIds: the roles of the organization known now
	signal organizationRoleCreationRequested(var knownRoleIds)

	readonly property bool isNew: partyRoleView.role === null
	readonly property bool isSystem: partyRoleView.role !== null && partyRoleView.role.isSystem === true
	readonly property bool isOwnRole: partyRoleView.isNew || (!partyRoleView.isSystem && partyRoleView.role.ownerTenantId === partyRoleView.tenantId)
	readonly property bool isEditable: partyRoleView.canEdit && partyRoleView.isOwnRole
	readonly property bool isArchived: partyRoleView.role !== null && partyRoleView.role.isArchived === true
	// An archived role is restored before it is changed
	readonly property bool isChangeable: partyRoleView.isEditable && !partyRoleView.isArchived
	// The roles to give: of an own role, and the own template of the organization of a system role.
	// They change the permissions given in the contracts: only the ones who give them change them
	readonly property bool isTemplateChangeable: partyRoleView.canEdit && partyRoleView.canGive
		&& (partyRoleView.isOwnRole || partyRoleView.isSystem) && !partyRoleView.isArchived
	// Save sends the general part of an own role and the roles to give
	readonly property bool isSavable: partyRoleView.isChangeable || partyRoleView.isTemplateChangeable

	// The working copy: the fields of PartyRoleInput but the template
	property var roleData: ({})
	// The template of the form, saved or not: the roles of the organization it gives
	property var grantedRoleIds: []
	property bool isTemplateAutoGiven: false
	readonly property var savedGrantedRoleIds: partyRoleView.role !== null ? (partyRoleView.role.grantedRoleIds || []) : []
	// What the saved template gives, computed by the server from its roles
	readonly property var savedTemplatePermissionIds: partyRoleView.role !== null ? (partyRoleView.role.templatePermissionIds || []) : []
	// The product whose contracts the saved template is given in
	readonly property string templateProductId: partyRoleView.role !== null ? (partyRoleView.role.templateProductId || "") : ""
	// The saved template gives roles of another product: they are not read here, and other roles move it to this product
	readonly property bool isTemplateOfOtherProduct: partyRoleView.savedGrantedRoleIds.length > 0 && partyRoleView.templateProductId !== ""
		&& partyRoleView.templateProductId !== AuthorizationController.productId
	// The template of the form differs from the saved one: the contracts get the saved one
	readonly property bool isTemplateChanged: partyRoleView.grantedRoleIds.slice().sort().join("\n") !== partyRoleView.savedGrantedRoleIds.slice().sort().join("\n")

	// Shown only when the role cannot be changed
	readonly property string hintText: partyRoleView.isSystem
		? (partyRoleView.isTemplateChangeable ? qsTr("System role: only the roles to give are of your organization") : qsTr("System role, read only"))
		: !partyRoleView.isEditable ? qsTr("Read only")
		: partyRoleView.isArchived ? qsTr("Archived. Restore the role to change it") : ""

	Component.onCompleted: {
		partyRoleView.fill()
	}

	// The role the form was filled from; the same role read again keeps the changes of the form
	property string __filledRoleId: ""
	property bool __isFilled: false

	// A dialog gives the role after the form is created
	onRoleChanged: {
		// The catalog does not know the saved role yet, or an older answer came late: the form stays the one of the role
		if (!partyRoleView.role && partyRoleView.__filledRoleId !== "")
			return
		var roleId = partyRoleView.role ? partyRoleView.role.roleId : ""
		if (partyRoleView.__isFilled && roleId === partyRoleView.__filledRoleId)
			return
		partyRoleView.fill()
		partyRoleView.__updatePagesGui()
	}

	function fill() {
		var role = partyRoleView.role
		partyRoleView.__filledRoleId = role ? role.roleId : ""
		partyRoleView.__isFilled = true
		partyRoleView.roleData = {"roleId": role ? role.roleId : "", "name": role ? (role.name || "") : "", "description": role ? (role.description || "") : "",
							 "isPartyRole": role ? role.isPartyRole === true : true, "isLinkRole": role ? role.isLinkRole === true : true,
							 "pairedRoleId": role ? (role.pairedRoleId || "") : ""}
		partyRoleView.grantedRoleIds = role ? (role.grantedRoleIds || []).slice() : []
		partyRoleView.isTemplateAutoGiven = role ? role.isTemplateAutoGiven === true : false
	}

	// The role of the form was saved: from now on Save changes it, also before the roles are read again or when they
	// cannot be read. The read role then keeps the changes made in the form meanwhile
	function setSavedRoleId(roleId) {
		partyRoleView.roleData.roleId = roleId
		partyRoleView.__filledRoleId = roleId
	}

	// The page Roles to give reads the roles of the organization: the new one is found there
	onRolesKnownBeforeChanged: {
		if (partyRoleView.rolesKnownBefore.length > 0 && multiPageView.getIndexById("Template") >= 0)
			partyRoleView.openTemplatePage()
	}

	// The roles created since are chosen, not saved: the page Roles to give shows them to be saved
	function __addNewRoles() {
		if (partyRoleView.rolesKnownBefore.length === 0 || !partyRoleView.isTemplateChangeable || !partyRoleView.contractsApiClient)
			return
		var roles = partyRoleView.contractsApiClient.grantableRoles || []
		var grantedRoleIds = partyRoleView.grantedRoleIds.slice()
		for (var i = 0; i < roles.length; i++) {
			if (partyRoleView.rolesKnownBefore.indexOf(roles[i].roleId) < 0 && grantedRoleIds.indexOf(roles[i].roleId) < 0)
				grantedRoleIds.push(roles[i].roleId)
		}
		partyRoleView.rolesKnownBefore = []
		partyRoleView.grantedRoleIds = grantedRoleIds
		partyRoleView.__updatePagesGui()
	}

	// The roles that can be the other side of a link of this one, the role itself for a symmetric one
	function pairedRoles() {
		var result = []
		var roles = partyRoleView.contractsApiClient ? partyRoleView.contractsApiClient.partyRoles : []
		var pairedRoleId = partyRoleView.roleData.pairedRoleId || ""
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

	// Opens the page Roles to give, e.g. from the page Contracts when no roles are given
	function openTemplatePage() {
		multiPageView.activatePage(multiPageView.getIndexById("Template"))
	}

	// The role of the parties is left for the new role of the organization: the roles chosen and not saved are lost
	function requestOrganizationRoleCreation() {
		var knownRoleIds = []
		var roles = partyRoleView.contractsApiClient ? (partyRoleView.contractsApiClient.grantableRoles || []) : []
		for (var i = 0; i < roles.length; i++)
			knownRoleIds.push(roles[i].roleId)
		// No roles known yet: an id nobody has keeps the list from being empty
		if (knownRoleIds.length === 0)
			knownRoleIds.push("")
		if (!partyRoleView.isTemplateChanged) {
			partyRoleView.organizationRoleCreationRequested(knownRoleIds)
			return
		}
		ModalDialogManager.showConfirmationDialog(qsTr("Create a role"),
												  qsTr("The roles to give are not saved. Leave this role and lose them?"),
												  function(result) {
													  if (result === Enums.yes)
														  partyRoleView.organizationRoleCreationRequested(knownRoleIds)
												  }, true)
	}

	// The template is chosen in an own role and in a system role; a role of another organization has none to show
	readonly property bool isTemplatePageShown: partyRoleView.canEdit && (partyRoleView.isOwnRole || partyRoleView.isSystem)
	// The contracts the template is given in: a saved role only
	readonly property bool isContractsPageShown: !partyRoleView.isNew && partyRoleView.isTemplateChangeable && partyRoleView.canGive

	onIsTemplatePageShownChanged: {
		partyRoleView.__updateOptionalPages()
	}

	onIsContractsPageShownChanged: {
		partyRoleView.__updateOptionalPages()
	}

	// MultiPageView appends pages only: the optional ones are added again in their order when one of them changes
	function __updateOptionalPages() {
		// The page General comes first: the optional ones follow it once it is there
		if (multiPageView.getIndexById("General") < 0)
			return
		var hasTemplate = multiPageView.getIndexById("Template") >= 0
		var hasContracts = multiPageView.getIndexById("Contracts") >= 0
		if (hasTemplate === partyRoleView.isTemplatePageShown && hasContracts === partyRoleView.isContractsPageShown)
			return
		if (hasContracts)
			multiPageView.removePage("Contracts")
		if (hasTemplate)
			multiPageView.removePage("Template")
		if (partyRoleView.isTemplatePageShown)
			multiPageView.addPage("Template", qsTr("Roles to give"), templatePageComp, "Icons/Key")
		if (partyRoleView.isContractsPageShown)
			multiPageView.addPage("Contracts", qsTr("Contracts"), contractsPageComp, "Icons/Assignment")
		// A removed page rebuilds the pages: the current one is shown again
		var current = Math.max(0, Math.min(multiPageView.currentIndex, multiPageView.pagesModel.count - 1))
		multiPageView.currentIndex = -1
		multiPageView.activatePage(current)
	}

	// The role is being sent to be saved; catalogRequestFinished of the client answers the requestId
	signal saveSent(int requestId)

	// Saving takes back at once what the saved template gave: the roles taken out, or all it gave in another product
	function __takeBackText() {
		if (partyRoleView.isNew || !partyRoleView.isTemplateChanged)
			return ""
		if (partyRoleView.isTemplateOfOtherProduct)
			return qsTr("The role gives roles in %1. Saving gives the chosen roles in this product instead and takes back at once what it gave in %1. Save?").arg(partyRoleView.templateProductId)
		for (var i = 0; i < partyRoleView.savedGrantedRoleIds.length; i++) {
			if (partyRoleView.grantedRoleIds.indexOf(partyRoleView.savedGrantedRoleIds[i]) < 0)
				return qsTr("The roles taken out are taken back at once in every contract the role gave them in. Save?")
		}
		return ""
	}

	// Sends the role, after a confirmation when it takes permissions back; false, with the errors shown, when the form
	// is not valid or the confirmation is asked. saveSent tells when it is sent
	function save() {
		if (!partyRoleView.contractsApiClient || !partyRoleView.isSavable)
			return false
		partyRoleView.__updateFromPages()
		var generalIndex = multiPageView.getIndexById("General")
		if (!partyRoleView.roleData.name || partyRoleView.roleData.name.trim() === "") {
			multiPageView.activatePage(generalIndex)
			var generalPage = multiPageView.getPageById("General")
			if (generalPage)
				generalPage.revealErrors()
			return false
		}
		if (!partyRoleView.roleData.isPartyRole && !partyRoleView.roleData.isLinkRole) {
			multiPageView.activatePage(generalIndex)
			PopupManager.addWarningMessage(qsTr("A role is used for a party, in a link or both: turn one of them on"), true)
			return false
		}
		var takeBackText = partyRoleView.__takeBackText()
		if (takeBackText !== "") {
			ModalDialogManager.showConfirmationDialog(qsTr("Take back roles"), takeBackText, function(result) {
				if (result === Enums.yes)
					partyRoleView.__send()
			}, true)
			return false
		}
		partyRoleView.__send()
		return true
	}

	function __send() {
		var requestId = partyRoleView.contractsApiClient.nextRequestId()
		partyRoleView.saveSent(requestId)
		partyRoleView.contractsApiClient.savePartyRole(partyRoleView.tenantId, {
			"roleId": partyRoleView.roleData.roleId,
			"name": partyRoleView.roleData.name.trim(),
			"description": (partyRoleView.roleData.description || "").trim(),
			"isPartyRole": partyRoleView.roleData.isPartyRole,
			"isLinkRole": partyRoleView.roleData.isLinkRole,
			"pairedRoleId": partyRoleView.roleData.pairedRoleId || "",
			// The template is of the product of the request
			"templateProductId": "",
			"grantedRoleIds": partyRoleView.grantedRoleIds,
			"isTemplateAutoGiven": partyRoleView.isTemplateAutoGiven && partyRoleView.grantedRoleIds.length > 0}, requestId)
	}

	Connections {
		target: partyRoleView.contractsApiClient

		function onPartyRolesReceived() {
			var generalPage = multiPageView.getPageById("General")
			if (generalPage)
				generalPage.updatePairedRoles()
		}

		function onGrantableRolesReceived() {
			partyRoleView.__addNewRoles()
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

		visible: partyRoleView.hintText !== ""
		elide: Text.ElideRight
		text: partyRoleView.hintText
		font.pixelSize: Style.fontSizeS
		color: Style.inactiveTextColor
	}

	MultiPageView {
		id: multiPageView

		// Its few pages are tabs, as in the other editors of the organization
		tabsOnTop: true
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
			partyRoleView.__updateOptionalPages()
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
				pairedCB.currentIndex = pairedModel.fill(partyRoleView.pairedRoles(), "roleId", "name", partyRoleView.roleData.pairedRoleId || "")
			}

			function updateGui() {
				nameInput.text = partyRoleView.roleData.name || ""
				descriptionInput.text = partyRoleView.roleData.description || ""
				partySwitch.checked = partyRoleView.roleData.isPartyRole === true
				linkSwitch.checked = partyRoleView.roleData.isLinkRole === true
				generalPage.updatePairedRoles()
			}

			function updateModel() {
				partyRoleView.roleData.name = nameInput.text
				partyRoleView.roleData.description = descriptionInput.text
				partyRoleView.roleData.isPartyRole = partySwitch.checked
				partyRoleView.roleData.isLinkRole = linkSwitch.checked
				partyRoleView.roleData.pairedRoleId = pairedModel.idAt(pairedCB.currentIndex)
			}

			// The form holds the data, so the requirements live with the page
			PageRequirement {
				pageView: multiPageView
				pageId: "General"
				name: qsTr("Name")
				isMissing: nameInput.text.trim() === ""
			}

			PageRequirement {
				pageView: multiPageView
				pageId: "General"
				name: qsTr("Role of a party or in a link")
				isMissing: !partySwitch.checked && !linkSwitch.checked
			}

			ChoiceModel {
				id: pairedModel
			}

			NotBlankValidator {
				id: nameValidator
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
							objectName: "PartyRoleNameInput"
							isRequired: true
							showErrorWhenInvalid: true
							deferErrorUntilEdited: true
							errorText: qsTr("Enter the name of the role")
							textInputValidator: nameValidator
							name: qsTr("Name")
							readOnly: !partyRoleView.isChangeable
							placeHolderText: qsTr("e.g. Subscriber")
						}

						TextInputElementView {
							id: descriptionInput
							name: qsTr("Description")
							readOnly: !partyRoleView.isChangeable
							placeHolderText: qsTr("Optional")
						}

						SwitchElementView {
							id: partySwitch
							name: qsTr("Role of a party")
							description: qsTr("Offered when a party is added to a contract")
							readOnly: !partyRoleView.isChangeable
						}

						SwitchElementView {
							id: linkSwitch
							name: qsTr("Role in a link")
							description: partySwitch.checked || linkSwitch.checked
										 ? qsTr("Offered for the sides of a link between two parties")
										 : qsTr("Turn on at least one of them")
							descriptionColor: partySwitch.checked || linkSwitch.checked ? Style.inactiveTextColor : Style.errorTextColor
							readOnly: !partyRoleView.isChangeable
						}

						ClearableComboBoxElementView {
							id: pairedCB
							name: qsTr("Paired role")
							description: qsTr("The other side of a link, e.g. Customer for Supplier")
							model: pairedModel
							changeable: partyRoleView.isChangeable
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
			roleView: partyRoleView
		}
	}

	// --- The contracts the template is given in ---
	Component {
		id: contractsPageComp

		PartyRoleContractsPage {
			roleView: partyRoleView
		}
	}
}
