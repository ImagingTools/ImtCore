// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtauthgui 1.0

/**
 * ContractAllocationDetailsDialog
 *
 * The whole list of the permissions one party of a contract gives another one, read only: a party reads it before it signs.
 */
Dialog {
	id: detailsDialog

	title: qsTr("Permissions given")
	width: Math.max(Style.sizeHintM, Math.min(ModalDialogManager.activeView.width - 2 * Style.marginXXL, Style.sizeHintXXL))

	// Who gives the permissions to whom, until when and the comment, as shown in the table
	property string description: ""
	property var permissionIds: []
	// The groups of the permissions of the product, for their names
	property var catalog: []

	// The parameters of openDialog are set after the dialog is created: it is set up when it starts
	onStarted: {
		addButton(Enums.close, qsTr("Close"), true)
		if (detailsDialog.contentItem)
			detailsDialog.contentItem.init()
	}

	contentComp: Component {
		Item {
			id: detailsContent

			width: detailsDialog.width
			height: detailsColumn.height + 2 * Style.marginXL

			function init() {
				permissionsView.rebuildFromFlatArray(ContractTexts.scopedPermissionGroups(detailsDialog.catalog || [], detailsDialog.permissionIds))
				permissionsView.applySelection(detailsDialog.permissionIds)
			}

			Column {
				id: detailsColumn

				anchors.top: parent.top
				anchors.topMargin: Style.marginXL
				anchors.left: parent.left
				anchors.leftMargin: Style.marginXL
				anchors.right: parent.right
				anchors.rightMargin: Style.marginXL

				spacing: Style.marginM

				BaseText {
					width: parent.width
					wrapMode: Text.WordWrap
					text: detailsDialog.description
				}

				PermissionsTableView {
					id: permissionsView
					objectName: "GivenPermissionsTable"
					width: parent.width
					height: Math.max(Style.sizeHintS, ModalDialogManager.activeView.height - 360)
					showDetails: false
					readOnly: true
					selectedOnly: true
				}
			}
		}
	}
}
