// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtauthgui 1.0

/**
 * ContractAllocationBulkDialog
 *
 * Gives the template of a role of the organization to the parties of many contracts at once, e.g. to every subscriber.
 * The parties it may give permissions to now are listed; the ones in the role of the template and not given it yet are
 * ticked. The permissions given then follow the template: a change of the role changes them in every contract.
 * The answer tells for each party whether it was given, had it already or was refused, and why.
 */
Dialog {
	id: bulkDialog

	width: Math.min(ModalDialogManager.activeView.width - 2 * Style.marginXL, Style.sizeHintXXXL)
	title: qsTr("Give the template to the parties of contracts")
	notClosingButtons: Enums.ok

	property string tenantId: ""
	// ContractsApiClient
	property var contractsApiClient: null
	// The role whose template is given: {roleId, name, templatePermissionIds}
	property var templateRole: null

	property bool __isGiving: false
	// The answer of the server, empty before it
	property var __results: []

	onStarted: {
		addButton(Enums.ok, qsTr("Give"), false, false, "primary")
		addButton(Enums.cancel, qsTr("Close"), true)
		if (bulkDialog.contractsApiClient && bulkDialog.templateRole)
			bulkDialog.contractsApiClient.fetchAllocationTargets(bulkDialog.tenantId, bulkDialog.templateRole.roleId)
	}

	onFinished: {
		var content = bulkDialog.contentItem
		if (buttonId != Enums.ok || !content || bulkDialog.__isGiving)
			return
		var targets = content.checkedTargets()
		if (targets.length === 0)
			return
		bulkDialog.__isGiving = true
		bulkDialog.contractsApiClient.givePermissionsToMany(bulkDialog.tenantId, bulkDialog.templateRole.roleId, targets)
	}

	function __updateOk(content) {
		if (bulkDialog.buttons)
			bulkDialog.buttons.setButtonState(Enums.ok, content.checkedCount > 0 && !bulkDialog.__isGiving)
	}

	Connections {
		target: bulkDialog.contractsApiClient

		function onAllocationTargetsReceived() {
			if (bulkDialog.contentItem)
				bulkDialog.contentItem.fill()
		}

		function onPermissionsGivenToMany(results) {
			if (!bulkDialog.__isGiving)
				return
			bulkDialog.__isGiving = false
			bulkDialog.__results = results || []
			// The marks of the given parties come from the server again
			bulkDialog.contractsApiClient.fetchAllocationTargets(bulkDialog.tenantId, bulkDialog.templateRole.roleId)
		}

		function onCommandFailed(command, errorMessage) {
			if (command === "GiveContractPermissionsToMany" && bulkDialog.__isGiving) {
				bulkDialog.__isGiving = false
				PopupManager.addErrorMessage(errorMessage, true)
				if (bulkDialog.contentItem)
					bulkDialog.__updateOk(bulkDialog.contentItem)
			}
		}
	}

	contentComp: Component {
		Item {
			id: bulkContent

			width: bulkDialog.width
			height: Math.min(bulkColumn.height + 2 * Style.marginXL, ModalDialogManager.activeView.height - 200)

			property var __rows: []
			property int checkedCount: 0

			readonly property string __roleId: bulkDialog.templateRole ? bulkDialog.templateRole.roleId : ""

			function __resultOf(contractId, granteeTenantId) {
				for (var i = 0; i < bulkDialog.__results.length; i++) {
					var result = bulkDialog.__results[i]
					if (result.contractId === contractId && result.granteeTenantId === granteeTenantId)
						return result
				}
				return null
			}

			function __resultText(target) {
				var result = bulkContent.__resultOf(target.contractId, target.granteeTenantId)
				if (result !== null && result.status === "Failed")
					return qsTr("Refused: %1").arg(result.errorMessage || "")
				if (result !== null && result.status === "Done")
					return qsTr("Given now")
				if (target.isGiven)
					return qsTr("Given")
				return ""
			}

			// The parties in the role of the template are ticked unless they have it
			function fill() {
				var targets = bulkDialog.contractsApiClient ? (bulkDialog.contractsApiClient.allocationTargets || []) : []
				var rows = []
				var count = 0
				for (var i = 0; i < targets.length; i++) {
					var target = targets[i]
					var isChecked = !target.isGiven && target.granteeRoleId === bulkContent.__roleId
					if (isChecked)
						count++
					rows.push({"id": target.contractId + "/" + target.granteeTenantId,
							   "contractId": target.contractId,
							   "granteeTenantId": target.granteeTenantId,
							   "isGiven": target.isGiven === true,
							   "isChecked": isChecked,
							   "contract": target.number ? target.number + " " + (target.name || "") : (target.name || qsTr("Draft")),
							   "party": target.granteeName || target.granteeTenantId,
							   "role": target.granteeRoleName || "",
							   "state": ContractTexts.contractStateText(target.state),
							   "result": bulkContent.__resultText(target)})
				}
				bulkContent.__rows = rows
				bulkContent.checkedCount = count
				bulkDialog.__updateOk(bulkContent)
			}

			function setChecked(rowId, isChecked) {
				var count = 0
				for (var i = 0; i < bulkContent.__rows.length; i++) {
					if (bulkContent.__rows[i].id === rowId)
						bulkContent.__rows[i].isChecked = isChecked
					if (bulkContent.__rows[i].isChecked)
						count++
				}
				bulkContent.checkedCount = count
				bulkDialog.__updateOk(bulkContent)
			}

			// Every party not given the template yet, or none
			function checkAll(isChecked) {
				var rows = []
				var count = 0
				for (var i = 0; i < bulkContent.__rows.length; i++) {
					var row = bulkContent.__rows[i]
					row.isChecked = isChecked && !row.isGiven
					if (row.isChecked)
						count++
					rows.push(row)
				}
				bulkContent.__rows = rows
				bulkContent.checkedCount = count
				bulkDialog.__updateOk(bulkContent)
			}

			function checkedTargets() {
				var targets = []
				for (var i = 0; i < bulkContent.__rows.length; i++) {
					if (bulkContent.__rows[i].isChecked)
						targets.push({"contractId": bulkContent.__rows[i].contractId, "granteeTenantId": bulkContent.__rows[i].granteeTenantId})
				}
				return targets
			}

			Column {
				id: bulkColumn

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
					font.pixelSize: Style.fontSizeS
					color: Style.inactiveTextColor
					text: qsTr("The template of the role %1 is given to the ticked parties. The permissions then follow the template: a change of the role changes them in every contract. The parties in this role that have no template yet are ticked; each receiving organization gives the permissions to its groups.")
						.arg(bulkDialog.templateRole ? bulkDialog.templateRole.name : "")
				}

				Row {
					spacing: Style.marginM

					Button {
						text: qsTr("Tick all")
						enabled: !bulkDialog.__isGiving
						onClicked: {
							bulkContent.checkAll(true)
						}
					}

					Button {
						text: qsTr("Tick none")
						enabled: !bulkDialog.__isGiving
						onClicked: {
							bulkContent.checkAll(false)
						}
					}

					BaseText {
						anchors.verticalCenter: parent.verticalCenter
						text: qsTr("Ticked: %1").arg(bulkContent.checkedCount)
					}
				}

				BaseText {
					width: parent.width
					visible: bulkContent.__rows.length === 0
					wrapMode: Text.WordWrap
					text: qsTr("Your organization gives permissions in no contract now: it is linked with no party in a contract that is not over.")
				}

				Table {
					id: targetsTable

					width: parent.width
					height: Math.min(targetsTable.headerHeight + targetsTable.contentHeight, Math.max(Style.sizeHintS, ModalDialogManager.activeView.height - 420))
					visible: bulkContent.__rows.length > 0

					selectable: false
					elements: bulkContent.__rows
				}
			}

			TableHeaders {
				id: targetsHeaders

				Component.onCompleted: {
					addHeader("isChecked", "", false, false)
					addHeader("contract", qsTr("Contract"), false, false)
					addHeader("party", qsTr("Party"), false, false)
					addHeader("role", qsTr("Role"), false, false)
					addHeader("state", qsTr("State"), false, false)
					addHeader("result", qsTr("Template"), false, false)
					targetsTable.setColumnContentById("isChecked", checkedCellComp)
					targetsTable.headers = targetsHeaders

					// The check box needs a narrow column
					targetsTable.setWidth()
					let checkedIndex = targetsTable.getHeaderIndex("isChecked")
					if (checkedIndex >= 0 && targetsTable.widthDecorator.getItemsCount() > checkedIndex){
						targetsTable.widthDecorator.setData("Width", Style.sizeHintXXS, checkedIndex)
						targetsTable.widthDecorator.setData("WidthPercent", -1, checkedIndex)
						targetsTable.setWidth()
					}
				}
			}

			Component {
				id: checkedCellComp

				TableCellDelegateBase {
					id: checkedCell

					readonly property var rowData: checkedCell.getRowData()

					CheckBox {
						anchors.verticalCenter: parent.verticalCenter
						anchors.left: parent.left
						anchors.leftMargin: Style.marginM
						visible: checkedCell.rowData ? !checkedCell.rowData.isGiven : false
						checkState: checkedCell.rowData && checkedCell.rowData.isChecked ? Qt.Checked : Qt.Unchecked
						onCheckStateChanged: {
							if (checkedCell.rowData)
								bulkContent.setChecked(checkedCell.rowData.id, checkState === Qt.Checked)
						}
					}
				}
			}
		}
	}
}
