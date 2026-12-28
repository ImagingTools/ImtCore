// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcolgui 1.0
import imtcontrols 1.0
import imtauthgui 1.0
import imtguigql 1.0
import imtauthServerTokensSdl 1.0

/**
 * The servers of products that registered themselves, as the collection "ServerInstances": filters, search, sorting
 * and the commands Authorize, Permissions, Reject and Remove. A double click opens the authorization or the permissions.
 */
RemoteCollectionView {
	id: container

	collectionId: "ServerInstances"
	gqlGetListCommandId: ImtauthServerTokensSdlCommandIds.s_serverInstancesList
	documentCollectionFilter: null
	showRemoteChangesAlert: false
	additionalFieldIds: [
		ServerInstanceTypeMetaInfo.s_id,
		ServerInstanceTypeMetaInfo.s_typeId,
		ServerInstanceTypeMetaInfo.s_lastHostName
	]

	// The servers of one client product; all servers when empty
	property string clientProductId: ""
	property var apiClient: null

	// A server asks every 30 s by default: without a request for longer it is offline
	property int onlineTimeout: 120000
	property double now: Date.now()

	function getHeaders(){
		let headers = {}
		if (container.clientProductId !== ""){
			headers["clientProductId"] = container.clientProductId
		}

		return headers
	}

	Component.onCompleted: {
		table.setSortingInfo(ServerInstanceTypeMetaInfo.s_lastSeenAt, "DESC")
		table.nonSortableColumns = [ServerInstanceTypeMetaInfo.s_tokenLastUsedAt, ServerInstanceTypeMetaInfo.s_verificationCode]
		registerFieldFilterDelegate("statusFilter", statusFilterComp)
		if (container.clientProductId === ""){
			registerFieldFilterDelegate("productFilter", productFilterComp)
		}

		if (container.apiClient){
			container.apiClient.clientProductId = container.clientProductId
			container.apiClient.requestInstances()
			container.apiClient.requestProductServer()
		}
	}

	Timer {
		interval: 15000
		repeat: true
		running: container.visible
		onTriggered: {
			container.now = Date.now()
		}
	}

	ServerInstanceDialogs {
		id: dialogs
		apiClient: container.apiClient
	}

	function getStatusText(status){
		if (status === "Authorized"){
			return qsTr("Authorized")
		}

		if (status === "Rejected"){
			return qsTr("Rejected")
		}

		return qsTr("Waiting")
	}

	function getAgeText(value){
		if (!value){
			return ""
		}

		let time = new Date(String(value))
		let seconds = Math.floor((container.now - time.getTime()) / 1000)
		if (seconds < 60){
			return qsTr("Just now")
		}

		if (seconds < 3600){
			return qsTr("%1 min ago").arg(Math.floor(seconds / 60))
		}

		if (seconds < 86400){
			return qsTr("%1 h ago").arg(Math.floor(seconds / 3600))
		}

		return Qt.formatDateTime(time, "dd.MM.yyyy hh:mm:ss")
	}

	// Another host at the last request than at the registration means a copied server
	function isMoved(hostName, rowIndex){
		let lastHostName = String(container.table.elements.getData("lastHostName", rowIndex) || "")

		return lastHostName !== "" && lastHostName !== hostName
	}

	function getHostText(value, rowIndex){
		let hostName = String(value || "")
		if (!container.isMoved(hostName, rowIndex)){
			return hostName
		}

		return qsTr("%1, now %2").arg(hostName).arg(String(container.table.elements.getData("lastHostName", rowIndex)))
	}

	function getLastSeenText(value){
		return value ? container.getAgeText(value) : qsTr("Never")
	}

	// A server without a token has nothing to use; an issued token may still be unused
	function getTokenUsedText(value, rowIndex){
		if (String(container.table.elements.getData("status", rowIndex)) !== "Authorized"){
			return qsTr("No token")
		}

		return value ? container.getAgeText(value) : qsTr("Never used")
	}

	function isOnline(value){
		return value ? container.now - new Date(String(value)).getTime() < container.onlineTimeout : false
	}

	function getSelectedInstanceId(){
		let indexes = table.getSelectedIndexes()
		return indexes.length === 1 ? String(table.elements.getData("id", indexes[0])) : ""
	}

	onCommandActivated: {
		if (!container.commandsController){
			return
		}

		let instanceId = container.getSelectedInstanceId()
		if (commandId === "Edit" && instanceId !== ""){
			dialogs.openAuthorizeDialog(instanceId)
		}
		else if ((commandId === "Authorize" || commandId === "Permissions") && container.commandsController.commandIsEnabled(commandId)){
			dialogs.openAuthorizeDialog(instanceId)
		}
		else if (commandId === "Reject" && container.commandsController.commandIsEnabled(commandId)){
			dialogs.openRejectDialog(instanceId)
		}
	}

	// The product is the same in every row of the product card
	onHeadersChanged: {
		if (container.clientProductId !== ""){
			for (let i = table.headers.getItemsCount() - 1; i >= 0; i--){
				if (String(table.getHeaderId(i)) === ServerInstanceTypeMetaInfo.s_productName){
					table.headers.removeElement(i)
				}
			}
		}

		table.setColumnContentById(ServerInstanceTypeMetaInfo.s_status, statusCellComp)
		table.setColumnContentById(ServerInstanceTypeMetaInfo.s_hostName, hostCellComp)
		table.setColumnContentById(ServerInstanceTypeMetaInfo.s_lastSeenAt, lastSeenCellComp)
		table.setColumnContentById(ServerInstanceTypeMetaInfo.s_tokenLastUsedAt, tokenUsedCellComp)
		table.setColumnContentById(ServerInstanceTypeMetaInfo.s_firstSeenAt, dateCellComp)
		table.setColumnContentById(ServerInstanceTypeMetaInfo.s_verificationCode, codeCellComp)

		table.setColumnTextFunction(ServerInstanceTypeMetaInfo.s_status, container.getStatusText)
		table.setColumnTextFunction(ServerInstanceTypeMetaInfo.s_hostName, container.getHostText)
		table.setColumnTextFunction(ServerInstanceTypeMetaInfo.s_lastSeenAt, container.getLastSeenText)
		table.setColumnTextFunction(ServerInstanceTypeMetaInfo.s_tokenLastUsedAt, container.getTokenUsedText)
		table.setColumnTextFunction(ServerInstanceTypeMetaInfo.s_firstSeenAt, Functions.dateTimeText)

		if (table.headers.getItemsCount() > 0){
			container.applyColumnWidths()
		}
	}

	// Names and the host take what is left
	function applyColumnWidths(){
		instanceTableDecoratorModel.clear()
		let cellWidthModel = instanceTableDecoratorModel.addTreeModel("CellWidth")
		for (let i = 0; i < table.headers.getItemsCount(); i++){
			let headerId = String(table.getHeaderId(i))
			let width = -1
			if (headerId === ServerInstanceTypeMetaInfo.s_productVersion || headerId === ServerInstanceTypeMetaInfo.s_status){
				width = Style.sizeHintBXS
			}
			else if (headerId === ServerInstanceTypeMetaInfo.s_lastSeenAt || headerId === ServerInstanceTypeMetaInfo.s_tokenLastUsedAt
						|| headerId === ServerInstanceTypeMetaInfo.s_firstSeenAt || headerId === ServerInstanceTypeMetaInfo.s_verificationCode){
				width = Style.sizeHintXXXS
			}
			let index = cellWidthModel.insertNewItem()
			cellWidthModel.setData("Width", width, index)
		}
		table.tableDecorator = instanceTableDecoratorModel
	}

	TreeItemModel {
		id: instanceTableDecoratorModel
	}

	Component {
		id: statusFilterComp

		FieldFilterDelegate {
			name: qsTr("Status")
			defaultFieldFilter.m_fieldId: "Status"
			defaultFieldFilter.m_filterValueType: "String"

			function createOptions(){
				createAndAddOption("Pending", qsTr("Waiting"), "", true)
				createAndAddOption("Authorized", qsTr("Authorized"), "", true)
				createAndAddOption("Rejected", qsTr("Rejected"), "", true)
			}
		}
	}

	Component {
		id: productFilterComp

		CollectionFieldFilterDelegate {
			name: qsTr("Product")
			commandId: "ConnectedProductsList"
			fields: ["productId", "productName"]
			idField: "productId"
			titleField: "productName"
			textFilterFieldIds: ["productName"]
			sortByField: "productName"
			defaultFieldFilter.m_fieldId: "ClientProductId"
		}
	}

	// Authorized green, waiting amber, rejected red
	Component {
		id: statusCellComp

		TableCellDelegateBase {
			id: statusDelegate

			onReused: {
				let status = String(statusDelegate.getValue())
				statusBadge.text = container.getStatusText(status)
				if (status === "Authorized"){
					statusBadge.textColor = Style.successColor
					statusBadge.badgeColor = Style.successSubtleColor
				}
				else if (status === "Rejected"){
					statusBadge.textColor = Style.dangerColor
					statusBadge.badgeColor = Style.dangerSubtleColor
				}
				else{
					statusBadge.textColor = Style.attentionColor
					statusBadge.badgeColor = Style.attentionSubtleColor
				}
				statusBadge.badgeBorderColor = statusBadge.textColor
			}

			StatusBadge {
				id: statusBadge
				anchors.left: parent.left
				anchors.leftMargin: Style.marginM
				anchors.verticalCenter: parent.verticalCenter
				boldText: true
			}
		}
	}

	Component {
		id: hostCellComp

		TableCellDelegateBase {
			id: hostDelegate

			onReused: {
				let hostName = String(hostDelegate.getValue() || "")
				hostText.text = container.getHostText(hostName, hostDelegate.rowIndex)
				hostText.color = container.isMoved(hostName, hostDelegate.rowIndex) ? Style.errorTextColor : Style.textColor
			}

			TableCellText {
				id: hostText
				anchors.left: parent.left
				anchors.leftMargin: hostDelegate.rowDelegate ? hostDelegate.rowDelegate.textLeftMargin : 0
				anchors.right: parent.right
				anchors.verticalCenter: parent.verticalCenter
				rowDelegate: hostDelegate.rowDelegate
				columnIndex: hostDelegate.columnIndex
			}
		}
	}

	// A green dot while the server keeps asking, its last request as an age
	Component {
		id: lastSeenCellComp

		TableCellDelegateBase {
			id: lastSeenDelegate

			function updateText(){
				let value = lastSeenDelegate.getValue()
				lastSeenText.text = container.getLastSeenText(value)
				lastSeenText.color = value ? Style.textColor : Style.inactiveTextColor
				onlineDot.color = container.isOnline(value) ? Style.successColor : Style.inactiveTextColor
			}

			onReused: {
				lastSeenDelegate.updateText()
			}

			Connections {
				target: container

				function onNowChanged(){
					lastSeenDelegate.updateText()
				}
			}

			Rectangle {
				id: onlineDot
				anchors.left: parent.left
				anchors.leftMargin: Style.marginM
				anchors.verticalCenter: parent.verticalCenter
				width: 10
				height: 10
				radius: width / 2
			}

			BaseText {
				id: lastSeenText
				anchors.left: onlineDot.right
				anchors.leftMargin: Style.marginS
				anchors.right: parent.right
				anchors.rightMargin: Style.marginM
				anchors.verticalCenter: parent.verticalCenter
				elide: Text.ElideRight
			}
		}
	}

	Component {
		id: tokenUsedCellComp

		TableCellDelegateBase {
			id: tokenUsedDelegate

			function updateText(){
				let value = tokenUsedDelegate.getValue()
				let status = String(container.table.elements.getData("status", tokenUsedDelegate.rowIndex))
				tokenUsedText.text = container.getTokenUsedText(value, tokenUsedDelegate.rowIndex)
				tokenUsedText.color = status === "Authorized" && value ? Style.textColor : Style.inactiveTextColor
			}

			onReused: {
				tokenUsedDelegate.updateText()
			}

			Connections {
				target: container

				function onNowChanged(){
					tokenUsedDelegate.updateText()
				}
			}

			TableCellText {
				id: tokenUsedText
				anchors.left: parent.left
				anchors.leftMargin: tokenUsedDelegate.rowDelegate ? tokenUsedDelegate.rowDelegate.textLeftMargin : 0
				anchors.right: parent.right
				anchors.verticalCenter: parent.verticalCenter
				rowDelegate: tokenUsedDelegate.rowDelegate
				columnIndex: tokenUsedDelegate.columnIndex
			}
		}
	}

	Component {
		id: dateCellComp

		TableCellDateDelegate {}
	}

	// The code matters only while the server waits
	Component {
		id: codeCellComp

		TableCellDelegateBase {
			id: codeDelegate

			onReused: {
				let status = String(container.table.elements.getData("status", codeDelegate.rowIndex))
				codeText.text = codeDelegate.getValue() ? String(codeDelegate.getValue()) : ""
				codeText.color = status === "Pending" ? Style.textColor : Style.inactiveTextColor
				codeText.font.bold = status === "Pending"
			}

			TableCellText {
				id: codeText
				anchors.left: parent.left
				anchors.leftMargin: codeDelegate.rowDelegate ? codeDelegate.rowDelegate.textLeftMargin : 0
				anchors.right: parent.right
				anchors.verticalCenter: parent.verticalCenter
				rowDelegate: codeDelegate.rowDelegate
				columnIndex: codeDelegate.columnIndex
			}
		}
	}

	commandsDelegateComp: Component {
		CollectionViewCommandsDelegateBase {
			collectionView: container

			// Remove asks first and removes every selected server
			function onRemove(params){
				let instanceIds = container.getSelectedIds()
				if (instanceIds.length > 0){
					dialogs.openRemoveDialog(instanceIds)
				}
			}

			function updateStateCustomCommands(selection, commandsController, elementsModel){
				let status = selection && selection.length === 1 ? String(elementsModel.getData("status", selection[0])) : ""
				commandsController.setCommandIsEnabled("Authorize", status === "Pending" || status === "Rejected")
				commandsController.setCommandIsEnabled("Permissions", status === "Authorized")
				commandsController.setCommandIsEnabled("Reject", status === "Pending" || status === "Authorized")
			}
		}
	}
}
