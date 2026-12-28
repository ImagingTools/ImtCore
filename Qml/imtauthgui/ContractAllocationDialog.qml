// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtauthgui 1.0

/**
 * ContractAllocationDialog
 *
 * The permissions this organization gives a party it is linked with by the contract: the template of one of its roles,
 * which the permissions then follow, or permissions chosen among the ones it holds itself. The party receiving them
 * gives them to its groups; their members then work in this organization.
 *
 * The result is read in onFinished from contentItem: granteeTenantId, templateRoleId, permissionIds, validUntil(), comment.
 */
Dialog {
	id: allocationDialog

	// Up to 1000 px, narrower windows get the dialog at their width less the margins
	width: Math.min(ModalDialogManager.activeView.width - 2 * Style.marginXL, Style.sizeHintXXXL)

	// The parties this organization is linked with: [{tenantId, tenantName, roleIds}], roleIds their roles towards it
	property var partners: []
	// TenantManagementApiClient: the names of the permissions of the product arrive after the dialog opens
	property var tenantApiClient: null
	// ContractsApiClient and the organization: the server tells which permissions it may give
	property var contractsApiClient: null
	property string tenantId: ""
	// The ids the organization may give, as the server checks them; read when the dialog opens
	property var scopeIds: []
	property bool scopeRead: false
	property string scopeError: ""
	// The own roles of the organization with a template: [{roleId, name, templatePermissionIds}]
	property var templateRoles: []
	property bool personalAcceptanceRequired: true

	Connections {
		target: allocationDialog.tenantApiClient

		function onAllPermissionsReceived() {
			if (allocationDialog.contentItem)
				allocationDialog.contentItem.rebuildPermissions()
		}
	}

	// The permissions of the product the organization holds, as PermissionsTableView.rebuildFromFlatArray takes them
	function ownGroups() {
		return ContractTexts.scopedPermissionGroups(allocationDialog.tenantApiClient ? (allocationDialog.tenantApiClient.allPermissions || []) : [],
													allocationDialog.scopeIds)
	}

	// The parameters of openDialog are set after the dialog is created: it is set up when it starts
	onStarted: {
		addButton(Enums.ok, qsTr("Give"), false, false, "primary")
		addButton(Enums.cancel, qsTr("Cancel"), true)
		if (allocationDialog.tenantApiClient)
			allocationDialog.tenantApiClient.fetchAllPermissions()
		if (allocationDialog.contractsApiClient)
			allocationDialog.contractsApiClient.fetchGrantablePermissions(allocationDialog.tenantId, allocationDialog.scopeReceived)
		if (allocationDialog.contentItem)
			allocationDialog.contentItem.init()
	}

	function scopeReceived(payload, errorText) {
		// The answer can come after the dialog is closed
		if (!allocationDialog)
			return
		allocationDialog.scopeIds = payload && payload.permissionIds ? payload.permissionIds : []
		allocationDialog.scopeError = payload ? "" : (errorText || qsTr("Could not load the permissions"))
		allocationDialog.scopeRead = true
		if (allocationDialog.contentItem)
			allocationDialog.contentItem.rebuildPermissions()
	}

	// The button names how many permissions go; a date that has passed is no end
	function __updateOk(content) {
		var count = content.permissionIds.length
		allocationDialog.setButtonName(Enums.ok, count > 0 ? qsTr("Give %n permission(s)", "", count) : qsTr("Give"))
		allocationDialog.setButtonEnabled(Enums.ok, content.granteeTenantId !== "" && (content.templateRoleId !== "" || count > 0)
			&& !content.untilIsPast && !content.isDateWrong)
	}

	contentComp: Component {
		Item {
			id: allocationContent

			width: allocationDialog.width
			height: allocationColumn.height + 2 * Style.marginXL

			readonly property string granteeTenantId: partnerModel.idAt(partnerCB.currentIndex)
			readonly property string granteeName: partnerModel.nameAt(partnerCB.currentIndex)
			readonly property bool isGroupGrantee: allocationContent.partnerOf(allocationContent.granteeTenantId) !== null
				&& allocationContent.partnerOf(allocationContent.granteeTenantId).isGroup === true
			readonly property bool isAudienceGrantee: allocationContent.isGroupGrantee
				&& allocationContent.partnerOf(allocationContent.granteeTenantId).isAudience === true
			// The id of the choice without a template: ChoiceModel skips an item with an empty id
			readonly property string ownChoiceId: "OwnChoice"
			readonly property string sourceId: sourceModel.idAt(sourceCB.currentIndex)
			// Empty for the permissions chosen one by one
			readonly property string templateRoleId: allocationContent.sourceId === allocationContent.ownChoiceId ? "" : allocationContent.sourceId
			property var permissionIds: []
			readonly property string comment: commentInput.text.trim()
			property bool untilIsPast: false

			function checkUntil() {
				var until = allocationContent.validUntil()
				allocationContent.untilIsPast = until !== "" && new Date(until).getTime() < new Date().setHours(0, 0, 0, 0)
				allocationDialog.__updateOk(allocationContent)
			}

			// A text that is no date would give the permissions without an end
			readonly property bool isDateWrong: untilInput.isDateWrong

			// The time of the API of the end, empty while the contract is in force
			function validUntil() {
				return ContractTexts.pickerEndIso(untilInput)
			}

			function templateOf(roleId) {
				for (var i = 0; i < allocationDialog.templateRoles.length; i++) {
					if (allocationDialog.templateRoles[i].roleId === roleId)
						return allocationDialog.templateRoles[i]
				}
				return null
			}

			// A template shows its permissions read only, the own choice starts empty
			function rebuildPermissions() {
				permissionsView.rebuildFromFlatArray(allocationDialog.ownGroups())
				var role = allocationContent.templateOf(allocationContent.templateRoleId)
				permissionsView.applySelection(role !== null ? role.templatePermissionIds : [])
				allocationContent.permissionIds = role !== null ? role.templatePermissionIds : []
			}

			function sourceItems() {
				var items = []
				var partner = allocationContent.partnerOf(allocationContent.granteeTenantId)
				var roleIds = partner && partner.roleIds ? partner.roleIds : []
				for (var i = 0; i < allocationDialog.templateRoles.length; i++) {
					// The template of a role is given to a party in this role only
					if (roleIds.indexOf(allocationDialog.templateRoles[i].roleId) >= 0)
						items.push({"id": allocationDialog.templateRoles[i].roleId, "name": qsTr("Template of the role %1").arg(allocationDialog.templateRoles[i].name)})
				}
				items.push({"id": allocationContent.ownChoiceId, "name": qsTr("Permissions chosen one by one")})
				return items
			}

			function partnerOf(tenantId) {
				for (var i = 0; i < allocationDialog.partners.length; i++) {
					if (allocationDialog.partners[i].tenantId === tenantId)
						return allocationDialog.partners[i]
				}
				return null
			}

			// The templates follow the party receiving them: the one chosen stays while the party is in its role
			function updateSources() {
				var items = allocationContent.sourceItems()
				var currentId = allocationContent.sourceId
				var keptId = items[0].id
				for (var i = 0; i < items.length; i++) {
					if (items[i].id === currentId)
						keptId = currentId
				}
				sourceCB.currentIndex = sourceModel.fill(items, "id", "name", keptId)
			}

			function init() {
				var partners = allocationDialog.partners
				partnerCB.currentIndex = partnerModel.fill(partners, "tenantId", "tenantName", partners.length > 0 ? partners[0].tenantId : "")
				allocationContent.updateSources()
				allocationContent.rebuildPermissions()
			}

			onPermissionIdsChanged: {
				allocationDialog.__updateOk(allocationContent)
			}

			onIsDateWrongChanged: {
				allocationDialog.__updateOk(allocationContent)
			}

			onGranteeTenantIdChanged: {
				allocationContent.updateSources()
				allocationDialog.__updateOk(allocationContent)
			}

			onTemplateRoleIdChanged: {
				allocationContent.rebuildPermissions()
				allocationDialog.__updateOk(allocationContent)
			}

			ChoiceModel {
				id: partnerModel
			}

			ChoiceModel {
				id: sourceModel
			}

			Column {
				id: allocationColumn

				anchors.top: parent.top
				anchors.topMargin: Style.marginXL
				anchors.left: parent.left
				anchors.leftMargin: Style.marginXL
				anchors.right: parent.right
				anchors.rightMargin: Style.marginXL

				spacing: Style.marginL

				GroupElementView {
					width: parent.width

					ComboBoxElementView {
						id: partnerCB
						isRequired: true
						isSelectionRequired: true
						errorText: qsTr("Choose the party receiving the permissions")
						name: qsTr("To")
						model: partnerModel
					}

					ComboBoxElementView {
						id: sourceCB
						name: qsTr("Permissions")
						description: allocationContent.templateRoleId !== ""
									 ? qsTr("The permissions follow the template: a change of the role changes them in every contract it was given in")
									 : qsTr("Given once: a change of a template does not change them")
						model: sourceModel
					}
				}

				BaseText {
					width: parent.width
					wrapMode: Text.WordWrap
					font.pixelSize: Style.fontSizeS
					color: Style.inactiveTextColor
					text: allocationContent.isAudienceGrantee
						  ? (allocationDialog.personalAcceptanceRequired
							 ? qsTr("The users of the list get the selected permissions while the contract is in force, once they accept its terms.")
							 : qsTr("The users of the list get the selected permissions while the contract is in force. No personal acceptance is required."))
						  : allocationContent.isGroupGrantee
						  ? (allocationDialog.personalAcceptanceRequired
							 ? qsTr("Members of %1 get the selected permissions while the contract is in force, after accepting its terms.")
							 : qsTr("Members of %1 get the selected permissions while the contract is in force. No personal acceptance is required.")).arg(allocationContent.granteeName)
						  : (allocationContent.templateRoleId !== ""
						   ? qsTr("The template is edited in the role, on the page Roles of the parties. %1 gives the permissions to its groups; while the contract is in force, their members work in your organization with them.")
						   : qsTr("Choose among the permissions your organization holds. %1 gives them to its groups; while the contract is in force, their members work in your organization with them."))
						.arg(allocationContent.granteeName !== "" ? allocationContent.granteeName : qsTr("the party"))
				}

				// The permissions are the main part of the dialog: the table takes the room of the window
				PermissionsTableView {
					id: permissionsView
					width: parent.width
					height: Math.max(Style.sizeHintS, ModalDialogManager.activeView.height - 560)
					showDetails: false
					readOnly: allocationContent.templateRoleId !== ""
					emptyText: !allocationDialog.scopeRead
						? qsTr("Loading...")
						: allocationDialog.scopeError !== ""
							? allocationDialog.scopeError
							: qsTr("Your organization holds no permissions to give. They are chosen on the page Available permissions.")

					onSelectionChanged: {
						if (!permissionsView.readOnly)
							allocationContent.permissionIds = permissionsView.getCheckedIds(false)
					}
				}

				GroupElementView {
					width: parent.width

					DateTimePickerElementView {
						id: untilInput
						name: qsTr("Until")
						objectName: "AllocationUntil"
						description: qsTr("Empty: while the contract is in force")
						canShowCurrentDate: false
						onEditingFinished: allocationContent.checkUntil()
					}

					TextInputElementView {
						id: commentInput
						name: qsTr("Comment")
						placeHolderText: qsTr("Optional")
					}
				}

				InfoNoteView {
					objectName: "AllocationUntilPast"
					width: parent.width
					tone: "danger"
					text: allocationContent.untilIsPast ? qsTr("The date has passed: choose a later one, or leave it empty while the contract is in force.") : ""
				}
			}
		}
	}
}
