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
 * The contracts the template of a role is given in, a page of PartyRoleView, drawn like the lists of the members,
 * roles and groups: a search box with the commands on its line and SimpleCollectionTable. The parties in the role the
 * organization may give permissions to now are filtered on the server (a text, the ones without the template) and loaded
 * a portion at a time while the list is scrolled. A party in another role does not get the template of this one.
 * The template is given to the ticked parties, kept while
 * the list grows, or to every party without it that matches the filter. The result of each party is shown in its row.
 * The saved template is given: a changed one is saved first.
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

	readonly property int __portionSize: 50

	property bool __isGiving: false
	property bool __isLoading: false
	property bool __isLoadingMore: false
	// The offset of the portion asked for: 0 starts the list again
	property int __requestOffset: 0
	// One reading at a time: the answers carry no request, a later one could be taken for another
	property bool __isRequestRunning: false
	// The filter changed while a reading ran: its answer is dropped and the list read again
	property bool __isRefreshPending: false
	property int __totalCount: 0
	property int __notGivenCount: 0
	// The parties loaded so far
	property var __targets: []
	property var __rows: []
	// The ticked parties: key -> {contractId, granteeTenantId}
	property var __checked: ({})
	property int __checkedCount: 0
	// The answer to the last giving: key -> {status, errorMessage}
	property var __results: ({})
	property string __summary: ""

	readonly property bool __isOfOtherProduct: contractsPage.roleView ? contractsPage.roleView.isTemplateOfOtherProduct : false
	// The saved template chooses roles, though they may give nothing in a contract
	readonly property bool __hasGrantedRoles: contractsPage.roleView && contractsPage.roleView.savedGrantedRoleIds ? contractsPage.roleView.savedGrantedRoleIds.length > 0 : false
	readonly property bool __isTemplateWarning: !contractsPage.__hasTemplate || contractsPage.__isTemplateChanged
	readonly property string __statusText: contractsPage.__isOfOtherProduct
		? qsTr("The role gives its roles in the contracts of %1").arg(contractsPage.roleView.templateProductId)
		: !contractsPage.__hasTemplate && contractsPage.__hasGrantedRoles
		? qsTr("The roles give nothing your organization may give in contracts")
		: !contractsPage.__hasTemplate
		? qsTr("No roles are given yet")
		: contractsPage.__isTemplateChanged ? qsTr("Save the role to give the changed roles")
		: contractsPage.__isGiving ? qsTr("Giving...") : contractsPage.__summary

	function updateGui() {
		contractsPage.refresh()
	}

	function __key(contractId, granteeTenantId) {
		return contractId + "/" + granteeTenantId
	}

	function __filter() {
		return {"text": searchInput.text.trim(), "onlyNotGiven": notGivenSwitch.checked}
	}

	function __fetch(offset) {
		contractsPage.__requestOffset = offset
		contractsPage.__isRequestRunning = true
		contractsPage.__client.fetchAllocationTargets(contractsPage.roleView.tenantId, contractsPage.__roleId, contractsPage.__filter(),
													  offset, contractsPage.__portionSize)
	}

	// Another filter starts the list again
	function refresh() {
		if (!contractsPage.__client || contractsPage.__roleId === "")
			return
		contractsPage.__isLoading = true
		contractsPage.__isLoadingMore = false
		if (contractsPage.__isRequestRunning) {
			contractsPage.__isRefreshPending = true
			return
		}
		contractsPage.__fetch(0)
	}

	// The answer of a reading started before the filter changed is not taken: the list is read again
	function __takeRefreshPending() {
		if (!contractsPage.__isRefreshPending)
			return false
		contractsPage.__isRefreshPending = false
		contractsPage.__fetch(0)
		return true
	}

	function __loadMore() {
		if (contractsPage.__isRequestRunning || contractsPage.__isLoading || contractsPage.__isLoadingMore
				|| contractsPage.__targets.length >= contractsPage.__totalCount)
			return
		contractsPage.__isLoadingMore = true
		contractsPage.__fetch(contractsPage.__targets.length)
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
		var targets = contractsPage.__targets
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
					   "state": ContractTexts.contractStateText(target.state),
					   "result": contractsPage.__resultText(target)})
		}
		contractsPage.__rows = rows
	}

	// SimpleCollectionTable takes the rows as they are
	function createRow(item) {
		return item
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

	function clearChecked() {
		contractsPage.__checked = {}
		contractsPage.__checkedCount = 0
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
		ModalDialogManager.showConfirmationDialog(qsTr("Give the roles"),
												  qsTr("Give the roles to %1 parties?").arg(contractsPage.__notGivenCount),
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
			contractsPage.__isRequestRunning = false
			if (contractsPage.__takeRefreshPending())
				return
			var received = contractsPage.__client.allocationTargets || []
			contractsPage.__targets = contractsPage.__requestOffset === 0 ? received : contractsPage.__targets.concat(received)
			contractsPage.__isLoading = false
			contractsPage.__isLoadingMore = false
			contractsPage.__totalCount = contractsPage.__client.allocationTargetsTotalCount
			contractsPage.__notGivenCount = contractsPage.__client.allocationTargetsNotGivenCount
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

		// A failed reading of the list ends its loading; the client shows the error
		function onRequestFailed(message) {
			contractsPage.__isRequestRunning = false
			if (contractsPage.__takeRefreshPending())
				return
			contractsPage.__isLoading = false
			contractsPage.__isLoadingMore = false
		}

		function onCommandFailed(command, errorMessage) {
			if (command === "GiveContractPermissionsToMany" && contractsPage.__isGiving) {
				contractsPage.__isGiving = false
				PopupManager.addErrorMessage(errorMessage, true)
			}
		}
	}

	// The search box with the commands on its line, like SimpleCollectionPage
	Item {
		id: searchLine

		anchors.top: parent.top
		anchors.topMargin: Style.marginL
		anchors.left: parent.left
		anchors.leftMargin: Style.marginL
		anchors.right: parent.right
		anchors.rightMargin: Style.marginL

		height: Style.controlHeightM

		SearchTextInput {
			id: searchInput

			anchors.left: parent.left
			anchors.right: commandsRow.left
			anchors.rightMargin: Style.marginXL
			anchors.verticalCenter: parent.verticalCenter

			height: Style.controlHeightM
			placeHolderText: qsTr("Contract or party")

			onSearchChanged: {
				contractsPage.refresh()
			}
		}

		Row {
			id: commandsRow

			anchors.right: parent.right
			anchors.verticalCenter: parent.verticalCenter
			spacing: Style.marginL

			Text {
				text: qsTr("Clear")
				visible: contractsPage.__checkedCount > 0
				font.pixelSize: Style.fontSizeM
				font.bold: true
				color: Style.linkColor

				MouseArea {
					anchors.fill: parent
					cursorShape: Qt.PointingHandCursor
					onClicked: {
						contractsPage.clearChecked()
					}
				}
			}

			Text {
				id: giveTickedCommand

				readonly property bool isActive: contractsPage.__canGive && contractsPage.__checkedCount > 0

				text: qsTr("Give to ticked (%1)").arg(contractsPage.__checkedCount)
				font.pixelSize: Style.fontSizeM
				font.bold: true
				color: giveTickedCommand.isActive ? Style.linkColor : Style.inactiveTextColor
				opacity: giveTickedCommand.isActive ? 1.0 : 0.5

				MouseArea {
					anchors.fill: parent
					enabled: giveTickedCommand.isActive
					cursorShape: giveTickedCommand.isActive ? Qt.PointingHandCursor : Qt.ArrowCursor
					onClicked: {
						contractsPage.giveChecked()
					}
				}
			}

			Text {
				id: giveAllCommand

				readonly property bool isActive: contractsPage.__canGive && contractsPage.__notGivenCount > 0

				text: qsTr("Give to all found (%1)").arg(contractsPage.__notGivenCount)
				font.pixelSize: Style.fontSizeM
				font.bold: true
				color: giveAllCommand.isActive ? Style.linkColor : Style.inactiveTextColor
				opacity: giveAllCommand.isActive ? 1.0 : 0.5

				MouseArea {
					anchors.fill: parent
					enabled: giveAllCommand.isActive
					cursorShape: giveAllCommand.isActive ? Qt.PointingHandCursor : Qt.ArrowCursor
					onClicked: {
						contractsPage.giveAllMatching()
					}
				}
			}
		}
	}

	// The filters on the left, the state of the giving on the right
	Item {
		id: filterLine

		anchors.top: searchLine.bottom
		anchors.topMargin: Style.marginM
		anchors.left: searchLine.left
		anchors.right: searchLine.right

		height: Style.controlHeightM

		Row {
			anchors.left: parent.left
			anchors.verticalCenter: parent.verticalCenter
			spacing: Style.marginXL

			SwitchCustom {
				id: notGivenSwitch
				anchors.verticalCenter: parent.verticalCenter
				height: Style.controlHeightS
				text: qsTr("Not given yet")
				checked: true

				onCheckedChanged: {
					contractsPage.refresh()
				}
			}
		}

		Row {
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
				visible: !contractsPage.__hasTemplate && !contractsPage.__isOfOtherProduct
				text: qsTr("Choose roles")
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

	SimpleCollectionTable {
		id: targetsTable

		anchors.top: filterLine.bottom
		anchors.left: parent.left
		anchors.leftMargin: Style.marginL
		anchors.right: parent.right
		anchors.rightMargin: Style.marginL
		anchors.bottom: parent.bottom

		horizontalMargin: 0
		maximumWidth: targetsTable.width
		filterEnabled: false
		selectionEnabled: false
		actionHandler: contractsPage
		model: contractsPage.__rows
		columnIds: ["isChecked", "contract", "party", "state", "result"]
		columnNames: ["", qsTr("Contract"), qsTr("Party"), qsTr("State"), qsTr("Roles")]
		columnDelegateIds: ["isChecked"]
		columnDelegateComponents: [checkedCellComp]
		emptyText: qsTr("Nothing found")
		initialLoading: contractsPage.__isLoading && contractsPage.__rows.length === 0
		loadingMore: contractsPage.__isLoadingMore

		onLoadMoreRequested: {
			contractsPage.__loadMore()
		}

		Component.onCompleted: {
			columnWidthTimer.start()
		}
	}

	// The check box needs a narrow column, the contract and the result the widest ones.
	// Applied once SimpleCollectionTable has built its headers.
	Timer {
		id: columnWidthTimer

		interval: 0

		onTriggered: {
			var table = targetsTable.table
			table.setWidth()
			var checkedIndex = table.getHeaderIndex("isChecked")
			var contractIndex = table.getHeaderIndex("contract")
			var resultIndex = table.getHeaderIndex("result")
			if (checkedIndex >= 0 && table.widthDecorator.getItemsCount() > Math.max(checkedIndex, contractIndex, resultIndex)) {
				table.widthDecorator.setData("Width", Style.controlHeightM + 2 * Style.marginM, checkedIndex)
				table.widthDecorator.setData("WidthPercent", -1, checkedIndex)
				table.widthDecorator.setData("WidthPercent", 30, contractIndex)
				table.widthDecorator.setData("WidthPercent", 25, resultIndex)
				table.setWidth()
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
