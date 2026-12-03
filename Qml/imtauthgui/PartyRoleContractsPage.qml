// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtauthgui 1.0

/**
 * PartyRoleContractsPage
 *
 * The contracts the template of a role is given in, a page of PartyRoleView. The parties the organization may give
 * permissions to now are listed a page at a time, filtered on the server: by a text, the ones without the template,
 * the ones in the role. The template is given to the ticked parties, kept over the pages, or to every party without it
 * that matches the filter. The result of each party is shown in its row. The saved template is given: a changed one
 * is saved first.
 */
Item {
	id: contractsPage

	anchors.fill: parent

	// PartyRoleView
	property var roleView: null

	readonly property var __client: contractsPage.roleView ? contractsPage.roleView.contractsApiClient : null
	readonly property string __roleId: contractsPage.roleView && contractsPage.roleView.role ? contractsPage.roleView.role.roleId : ""
	readonly property bool __hasTemplate: contractsPage.roleView ? contractsPage.roleView.savedTemplatePermissionIds.length > 0 : false
	readonly property bool __isTemplateChanged: contractsPage.roleView ? contractsPage.roleView.isTemplateChanged : false
	readonly property bool __canGive: contractsPage.__hasTemplate && !contractsPage.__isTemplateChanged && !contractsPage.__isGiving

	property bool __isGiving: false
	property bool __isLoading: false
	property int __totalCount: 0
	property int __notGivenCount: 0
	property var __rows: []
	// The ticked parties over the pages: key -> {contractId, granteeTenantId}
	property var __checked: ({})
	property int __checkedCount: 0
	// The answer to the last giving: key -> {status, errorMessage}
	property var __results: ({})
	property string __summary: ""

	readonly property bool __isTemplateWarning: !contractsPage.__hasTemplate || contractsPage.__isTemplateChanged
	readonly property string __statusText: !contractsPage.__hasTemplate
		? qsTr("The template is empty")
		: contractsPage.__isTemplateChanged ? qsTr("Save the role to give the changed template")
		: contractsPage.__isGiving ? qsTr("Giving...") : contractsPage.__summary

	function updateGui() {
		contractsPage.refresh()
	}

	function __key(contractId, granteeTenantId) {
		return contractId + "/" + granteeTenantId
	}

	function __filter() {
		return {"text": searchInput.text.trim(), "onlyNotGiven": notGivenCheckBox.checkState === Qt.Checked, "onlyInRole": inRoleCheckBox.checkState === Qt.Checked}
	}

	function refresh() {
		if (!contractsPage.__client || contractsPage.__roleId === "")
			return
		contractsPage.__isLoading = true
		contractsPage.__client.fetchAllocationTargets(contractsPage.roleView.tenantId, contractsPage.__roleId, contractsPage.__filter(),
													  pagination.currentIndex * pagination.countElements, pagination.countElements)
	}

	// Another filter starts from its first page
	function __refreshFromStart() {
		if (pagination.currentIndex !== 0)
			pagination.currentIndex = 0
		else
			contractsPage.refresh()
	}

	function __resultText(target) {
		var result = contractsPage.__results[contractsPage.__key(target.contractId, target.granteeTenantId)]
		if (result && result.status === "Failed")
			return qsTr("Refused: %1").arg(result.errorMessage || "")
		if (result && result.status === "Done")
			return qsTr("Given now")
		return target.isGiven ? qsTr("Given") : ""
	}

	function __fillRows() {
		var targets = contractsPage.__client ? (contractsPage.__client.allocationTargets || []) : []
		var rows = []
		for (var i = 0; i < targets.length; i++) {
			var target = targets[i]
			var key = contractsPage.__key(target.contractId, target.granteeTenantId)
			rows.push({"id": key,
					   "contractId": target.contractId,
					   "granteeTenantId": target.granteeTenantId,
					   "isGiven": target.isGiven === true,
					   "isChecked": contractsPage.__checked[key] !== undefined,
					   "contract": target.number ? target.number + " " + (target.name || "") : (target.name || qsTr("Draft")),
					   "party": target.granteeName || target.granteeTenantId,
					   "role": target.granteeRoleName || "",
					   "state": ContractTexts.contractStateText(target.state),
					   "result": contractsPage.__resultText(target)})
		}
		contractsPage.__rows = rows
	}

	function setChecked(row, isChecked) {
		var checked = contractsPage.__checked
		if (isChecked)
			checked[row.id] = {"contractId": row.contractId, "granteeTenantId": row.granteeTenantId}
		else
			delete checked[row.id]
		contractsPage.__checked = checked
		contractsPage.__checkedCount = Object.keys(checked).length
	}

	// The parties of the page without the template, or none of all pages
	function checkPage(isChecked) {
		if (!isChecked) {
			contractsPage.__checked = {}
			contractsPage.__checkedCount = 0
		}
		else {
			for (var i = 0; i < contractsPage.__rows.length; i++) {
				if (!contractsPage.__rows[i].isGiven)
					contractsPage.setChecked(contractsPage.__rows[i], true)
			}
		}
		contractsPage.__fillRows()
	}

	function giveChecked() {
		var targets = []
		for (var key in contractsPage.__checked)
			targets.push(contractsPage.__checked[key])
		if (targets.length === 0 || !contractsPage.__canGive)
			return
		contractsPage.__isGiving = true
		contractsPage.__client.givePermissionsToMany(contractsPage.roleView.tenantId, contractsPage.__roleId, targets)
	}

	function giveAllMatching() {
		if (contractsPage.__notGivenCount === 0 || !contractsPage.__canGive)
			return
		var filter = contractsPage.__filter()
		ModalDialogManager.showConfirmationDialog(qsTr("Give the template"),
												  qsTr("Give the template to %1 parties?").arg(contractsPage.__notGivenCount),
												  function(result) {
													  if (result !== Enums.yes)
														  return
													  contractsPage.__isGiving = true
													  contractsPage.__client.givePermissionsToAllMatching(contractsPage.roleView.tenantId, contractsPage.__roleId, filter)
												  })
	}

	Connections {
		target: contractsPage.__client

		function onAllocationTargetsReceived() {
			contractsPage.__isLoading = false
			contractsPage.__totalCount = contractsPage.__client.allocationTargetsTotalCount
			contractsPage.__notGivenCount = contractsPage.__client.allocationTargetsNotGivenCount
			pagination.countAllElements = contractsPage.__totalCount
			pagination.pagesSize = Math.max(1, Math.ceil(contractsPage.__totalCount / pagination.countElements))
			contractsPage.__fillRows()
		}

		function onPermissionsGivenToMany(results) {
			if (!contractsPage.__isGiving)
				return
			contractsPage.__isGiving = false
			var map = {}
			var given = 0
			var unchanged = 0
			var refused = 0
			for (var i = 0; i < results.length; i++) {
				map[contractsPage.__key(results[i].contractId, results[i].granteeTenantId)] = results[i]
				if (results[i].status === "Done")
					given++
				else if (results[i].status === "Unchanged")
					unchanged++
				else
					refused++
			}
			contractsPage.__results = map
			contractsPage.__summary = qsTr("Given: %1, had it already: %2, refused: %3").arg(given).arg(unchanged).arg(refused)
			contractsPage.__checked = {}
			contractsPage.__checkedCount = 0
			contractsPage.refresh()
		}

		function onCommandFailed(command, errorMessage) {
			if (command === "GiveContractPermissionsToMany" && contractsPage.__isGiving) {
				contractsPage.__isGiving = false
				PopupManager.addErrorMessage(errorMessage, true)
			}
		}
	}

	// Row 1: the filter on the left, the giving on the right; a narrow dialog puts the giving below the filter
	Item {
		id: toolbar

		anchors.top: parent.top
		anchors.topMargin: Style.marginL
		anchors.left: parent.left
		anchors.leftMargin: Style.marginL
		anchors.right: parent.right
		anchors.rightMargin: Style.marginL

		readonly property int filterWidth: searchInput.width + notGivenItem.width + inRoleItem.width + 2 * Style.marginL
		readonly property bool isStacked: toolbar.filterWidth + Style.marginXL + giveRow.width > toolbar.width

		height: toolbar.isStacked ? filterFlow.height + Style.marginM + giveRow.height : Math.max(filterFlow.height, giveRow.height)

		Flow {
			id: filterFlow

			anchors.top: parent.top
			anchors.left: parent.left

			width: toolbar.isStacked ? toolbar.width : toolbar.filterWidth
			spacing: Style.marginL

			SearchTextInput {
				id: searchInput
				width: Style.sizeHintXS
				height: Style.controlHeightM
				placeHolderText: qsTr("Contract, party or role")

				onSearchChanged: {
					contractsPage.__refreshFromStart()
				}
			}

			Item {
				id: notGivenItem
				width: notGivenCheckBox.width
				height: Style.controlHeightM

				CheckBox {
					id: notGivenCheckBox
					anchors.verticalCenter: parent.verticalCenter
					text: qsTr("Without the template")
					checkState: Qt.Checked

					onCheckStateChanged: {
						contractsPage.__refreshFromStart()
					}
				}
			}

			Item {
				id: inRoleItem
				width: inRoleCheckBox.width
				height: Style.controlHeightM

				CheckBox {
					id: inRoleCheckBox
					anchors.verticalCenter: parent.verticalCenter
					text: qsTr("In this role only")

					onCheckStateChanged: {
						contractsPage.__refreshFromStart()
					}
				}
			}
		}

		Row {
			id: giveRow

			anchors.right: parent.right
			y: toolbar.isStacked ? filterFlow.height + Style.marginM : 0

			height: Style.controlHeightM
			spacing: Style.marginM

			Button {
				variant: "primary"
				text: qsTr("Give to ticked (%1)").arg(contractsPage.__checkedCount)
				enabled: contractsPage.__canGive && contractsPage.__checkedCount > 0
				onClicked: {
					contractsPage.giveChecked()
				}
			}

			Button {
				text: qsTr("Give to all found (%1)").arg(contractsPage.__notGivenCount)
				tooltipText: qsTr("Every party that matches the filter and has not the template yet, on all pages")
				enabled: contractsPage.__canGive && contractsPage.__notGivenCount > 0
				onClicked: {
					contractsPage.giveAllMatching()
				}
			}
		}
	}

	// Row 2: ticking on the left, the state of the giving on the right, under its buttons
	Item {
		id: statusBar

		anchors.top: toolbar.bottom
		anchors.topMargin: Style.marginM
		anchors.left: toolbar.left
		anchors.right: toolbar.right

		height: Math.max(tickRow.height, statusRow.height)

		Row {
			id: tickRow

			anchors.left: parent.left
			anchors.verticalCenter: parent.verticalCenter
			spacing: Style.marginL

			Text {
				text: qsTr("Tick the page")
				font.pixelSize: Style.fontSizeM
				color: tickPageMouse.enabled ? Style.linkColor : Style.inactiveTextColor

				MouseArea {
					id: tickPageMouse
					anchors.fill: parent
					enabled: !contractsPage.__isGiving && contractsPage.__rows.length > 0
					cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
					onClicked: {
						contractsPage.checkPage(true)
					}
				}
			}

			Text {
				text: qsTr("Tick none")
				font.pixelSize: Style.fontSizeM
				color: tickNoneMouse.enabled ? Style.linkColor : Style.inactiveTextColor

				MouseArea {
					id: tickNoneMouse
					anchors.fill: parent
					enabled: !contractsPage.__isGiving && contractsPage.__checkedCount > 0
					cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
					onClicked: {
						contractsPage.checkPage(false)
					}
				}
			}
		}

		Row {
			id: statusRow

			anchors.right: parent.right
			anchors.verticalCenter: parent.verticalCenter
			spacing: Style.marginM

			BaseText {
				anchors.verticalCenter: parent.verticalCenter
				font.pixelSize: Style.fontSizeS
				color: contractsPage.__isTemplateWarning ? Style.errorTextColor : Style.inactiveTextColor
				text: contractsPage.__statusText
			}

			Text {
				anchors.verticalCenter: parent.verticalCenter
				visible: !contractsPage.__hasTemplate
				text: qsTr("Choose permissions")
				font.pixelSize: Style.fontSizeS
				color: Style.linkColor

				MouseArea {
					anchors.fill: parent
					cursorShape: Qt.PointingHandCursor
					onClicked: {
						contractsPage.roleView.openTemplatePage()
					}
				}
			}
		}
	}

	Table {
		id: targetsTable

		anchors.top: statusBar.bottom
		anchors.topMargin: Style.marginM
		anchors.left: parent.left
		anchors.leftMargin: Style.marginL
		anchors.right: parent.right
		anchors.rightMargin: Style.marginL
		anchors.bottom: pagination.top
		anchors.bottomMargin: Style.marginM

		selectable: false
		elements: contractsPage.__rows
	}

	// The headers stay: the empty list says so under them
	BaseText {
		anchors.top: targetsTable.top
		anchors.topMargin: targetsTable.headerHeight + Style.marginXL
		anchors.horizontalCenter: targetsTable.horizontalCenter
		visible: !contractsPage.__isLoading && contractsPage.__rows.length === 0
		text: qsTr("Nothing found")
		color: Style.inactiveTextColor
	}

	Pagination {
		id: pagination

		anchors.bottom: parent.bottom
		anchors.bottomMargin: Style.marginL
		anchors.horizontalCenter: parent.horizontalCenter

		onCurrentIndexChanged: {
			contractsPage.refresh()
		}

		onCountElementsChanged: {
			contractsPage.__refreshFromStart()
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

			// The check box needs a narrow column, the contract and the result the widest ones
			targetsTable.setWidth()
			let checkedIndex = targetsTable.getHeaderIndex("isChecked")
			let contractIndex = targetsTable.getHeaderIndex("contract")
			let resultIndex = targetsTable.getHeaderIndex("result")
			if (checkedIndex >= 0 && targetsTable.widthDecorator.getItemsCount() > Math.max(checkedIndex, contractIndex, resultIndex)){
				targetsTable.widthDecorator.setData("Width", Style.controlHeightM + 2 * Style.marginM, checkedIndex)
				targetsTable.widthDecorator.setData("WidthPercent", -1, checkedIndex)
				targetsTable.widthDecorator.setData("WidthPercent", 30, contractIndex)
				targetsTable.widthDecorator.setData("WidthPercent", 25, resultIndex)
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
						contractsPage.setChecked(checkedCell.rowData, checkState === Qt.Checked)
				}
			}
		}
	}
}
