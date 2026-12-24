// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtauthgui 1.0

/**
 * PartnerPermissionsDialog
 *
 * The permission scope of a partner this organization set up: what the partner's owner, roles and sub-organizations may
 * hold. It is chosen within the scope of this organization, and the partner itself cannot change it.
 *
 * The dialog reads the scope when it opens and stays open until the server has saved the change.
 */
Dialog {
	id: permissionsDialog

	width: Math.min(ModalDialogManager.activeView.width - 2 * Style.marginXL, Style.sizeHintXXXL)
	title: qsTr("Permissions of %1").arg(permissionsDialog.partnerName)
	notClosingButtons: Enums.save

	// TenantManagementApiClient
	property var apiClient: null
	property string partnerId: ""
	property string partnerName: ""

	property var appliedIds: []
	property var availableIds: []
	// The applied permissions the list shows; the product may know no name for the others
	property var shownIds: []
	property bool isRead: false
	property bool isSaving: false
	property string readError: ""

	Connections {
		target: permissionsDialog.apiClient

		function onAllPermissionsReceived() {
			permissionsDialog.__rebuild()
		}
	}

	onContentItemChanged: {
		permissionsDialog.__rebuild()
	}

	// The parameters of openDialog are set after the dialog is created: it is set up when it starts
	onStarted: {
		addButton(Enums.save, qsTr("Save"), false, false, "primary")
		addButton(Enums.cancel, qsTr("Cancel"), true)
		permissionsDialog.apiClient.fetchAllPermissions()
		permissionsDialog.apiClient.fetchPartnerTenant(permissionsDialog.partnerId, permissionsDialog.partnerReceived)
	}

	onFinished: {
		if (buttonId == Enums.save && !permissionsDialog.isSaving && permissionsDialog.isChanged())
			permissionsDialog.save()
	}

	function partnerReceived(partner, errorText) {
		// The answer can come after the dialog is closed
		if (!permissionsDialog)
			return
		// Treating an absent list as an empty scope could revoke every permission.
		if (!partner || !partner.tenantPermissions || !partner.availablePermissions) {
			permissionsDialog.readError = errorText || qsTr("Could not load the permissions of the partner")
			permissionsDialog.isRead = true
			permissionsDialog.updateButtons()
			return
		}
		permissionsDialog.readError = ""
		permissionsDialog.appliedIds = permissionsDialog.__toStrings(partner.tenantPermissions)
		permissionsDialog.availableIds = permissionsDialog.__toStrings(partner.availablePermissions)
		permissionsDialog.isRead = true
		permissionsDialog.__rebuild()
	}

	function __toStrings(ids) {
		var result = []
		for (var i = 0; ids && i < ids.length; i++)
			result.push(String(ids[i]))
		return result
	}

	function __without(ids, excludedIds) {
		return ids.filter(function(id) { return excludedIds.indexOf(id) < 0 })
	}

	// The names of the permissions may arrive after the user has begun to choose: the choice stays
	function __rebuild() {
		if (!permissionsDialog.isRead || permissionsDialog.readError !== "" || !permissionsDialog.contentItem)
			return
		var view = permissionsDialog.contentItem.permissionsView
		var chosenIds = view.getCheckedIds().concat(permissionsDialog.__without(permissionsDialog.appliedIds, permissionsDialog.shownIds))
		view.rebuildFromFlatArray(ContractTexts.scopedPermissionGroups(permissionsDialog.apiClient.allPermissions || [], permissionsDialog.availableIds))
		view.applySelection(permissionsDialog.appliedIds)
		permissionsDialog.shownIds = view.getCheckedIds()
		view.applySelection(chosenIds)
		permissionsDialog.updateButtons()
	}

	// The checked permissions with the ones the list has no row for. Those this organization no longer holds itself
	// are left out: the server gives nothing beyond its scope.
	function chosenIds() {
		var hiddenIds = permissionsDialog.__without(permissionsDialog.appliedIds, permissionsDialog.shownIds)
		return permissionsDialog.contentItem.permissionsView.getCheckedIds().concat(
			hiddenIds.filter(function(id) { return permissionsDialog.availableIds.indexOf(id) >= 0 }))
	}

	function isChanged() {
		if (!permissionsDialog.isRead || permissionsDialog.readError !== "" || !permissionsDialog.contentItem)
			return false
		// Revoking permissions the creator has lost may be the only change, even with no visible rows.
		var checkedIds = permissionsDialog.contentItem.permissionsView.getCheckedIds()
		return permissionsDialog.__without(permissionsDialog.appliedIds, permissionsDialog.availableIds).length > 0
			|| permissionsDialog.__without(checkedIds, permissionsDialog.shownIds).length > 0
			|| permissionsDialog.__without(permissionsDialog.shownIds, checkedIds).length > 0
	}

	function updateButtons() {
		if (permissionsDialog.buttons && permissionsDialog.contentItem)
			permissionsDialog.buttons.setButtonState(Enums.save, !permissionsDialog.isSaving && permissionsDialog.isChanged())
	}

	// The dialog closes on the answer of the server; what is taken is confirmed first
	function save() {
		var takenCount = permissionsDialog.__without(permissionsDialog.appliedIds, permissionsDialog.chosenIds()).length
		if (takenCount === 0) {
			permissionsDialog.__send()
			return
		}

		ModalDialogManager.showConfirmationDialog(
			qsTr("Take permissions"),
			qsTr("%1 permission(s) will be taken from the owner, the roles and the sub-organizations of \"%2\". Continue?").arg(takenCount).arg(permissionsDialog.partnerName),
			function(result) {
				if (result === Enums.yes)
					permissionsDialog.__send()
			}
		)
	}

	function __send() {
		permissionsDialog.isSaving = true
		permissionsDialog.updateButtons()
		permissionsDialog.apiClient.setPartnerTenantPermissions(permissionsDialog.partnerId, permissionsDialog.chosenIds(), permissionsDialog.__saved)
	}

	function __saved(data, errorText) {
		if (!permissionsDialog)
			return
		permissionsDialog.isSaving = false
		permissionsDialog.updateButtons()
		if (!data) {
			PopupManager.addErrorMessage(errorText, true)
			return
		}
		PopupManager.addSuccessMessage(qsTr("The permissions of the partner were changed"), true)
		permissionsDialog.finished(Enums.close)
	}

	contentComp: Component {
		Item {
			id: permissionsContent

			width: permissionsDialog.width
			height: permissionsColumn.height + 2 * Style.marginXL

			property alias permissionsView: permissionsTable

			Column {
				id: permissionsColumn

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
					text: qsTr("Choose what this partner may do. Its owner holds every chosen permission; its roles, members and sub-organizations can be given only them. The partner cannot extend the list. Only the permissions of your organization can be chosen.")
					font.pixelSize: Style.fontSizeS
					color: Style.inactiveTextColor
				}

				PermissionsTableView {
					id: permissionsTable
					objectName: "PartnerPermissions"
					width: parent.width
					height: Math.max(Style.sizeHintS, ModalDialogManager.activeView.height - 2 * Style.sizeHintXXS)
					showDetails: false
					readOnly: permissionsDialog.isSaving
					emptyText: !permissionsDialog.isRead
						? qsTr("Loading...")
						: permissionsDialog.readError !== ""
							? permissionsDialog.readError
							: qsTr("Your organization holds no permissions to give.")

					onSelectionChanged: {
						permissionsDialog.updateButtons()
					}
				}
			}
		}
	}
}
