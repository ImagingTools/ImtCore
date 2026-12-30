// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtcolgui 1.0
import imtguigql 1.0
import imtbaseImtCollectionSdl 1.0
import imtbaseDocumentSharesSdl 1.0
import imtauthContractsSdl 1.0

/**
 * TenantDocumentSharesPage
 *
 * Shared Documents tab of the TenantEditor, and Shared documents page of a contract (contractId set):
 * the documents other organizations share with this one under their contracts, and the documents this organization
 * shares with others. Works on the organization of the current session.
 * Several shares are checked and handled at once: their terms changed or revoked by the owner,
 * declined, taken again or given to groups by the receiving organization.
 * Within a contract the organization also decides who of it sees the documents shared with it under the contract.
 *
 * An organization may share very many documents: both lists are read from the server a portion at a time, searched
 * and counted there, never whole.
 */
Item {
	id: sharesPage

	// The shares of this contract only; empty for every contract
	property string contractId: ""
	// The records of the organization for the contract, for its decision about the received documents
	property var privateInfo: null
	// The personal space of the user: it gives documents and receives none
	property bool isPersonal: false
	// Shown above the page where nothing else names it
	property string title: ""

	property string errorText: ""

	// The decision of the organization for the contract: a distribution mode, empty when the product decides
	property string contractDistributionMode: sharesPage.privateInfo && sharesPage.privateInfo.documentDistributionMode ? String(sharesPage.privateInfo.documentDistributionMode) : ""
	property var contractGroupIds: sharesPage.privateInfo && sharesPage.privateInfo.documentGroupIds ? sharesPage.privateInfo.documentGroupIds : []

	Component.onCompleted: {
		Events.subscribeEvent("NotificationsReceived", sharesPage.__onNotificationsReceived)
		if (!sharesPage.isPersonal)
			incomingProvider.fetch("")
		outgoingProvider.fetch("")
	}

	// After a change the loaded rows are read again, as many as were loaded
	function updateModel(){
		if (!sharesPage.isPersonal)
			incomingProvider.reload()
		outgoingProvider.reload()
	}

	// The states of the shares move also with the contracts and their lists of users, not only with the commands of
	// this page: the lists are read again when the page is shown again and when a notification tells such a change
	property bool __wasHidden: false
	readonly property var __shareChangeTypeIds: ["imtauth.ContractDocumentsReceived", "imtauth.ContractDocumentSharesChanged",
		"imtauth.ContractDocumentSharesDeclined", "imtauth.ContractDocumentSharesRevoked", "imtauth.ContractTermsAccepted",
		"imtauth.ContractTermsRefused", "imtauth.ContractAudienceRemoved", "imtauth.UserContractEnded", "imtauth.ContractCancelled",
		"imtauth.ContractSuperseded"]

	onVisibleChanged: {
		if (!sharesPage.visible){
			sharesPage.__wasHidden = true
		}
		else if (sharesPage.__wasHidden){
			sharesPage.__wasHidden = false
			sharesPage.updateModel()
		}
	}

	function __onNotificationsReceived(items){
		for (let i = 0; i < items.length; i++){
			if (sharesPage.__shareChangeTypeIds.indexOf(items[i].typeId) >= 0){
				Qt.callLater(sharesPage.updateModel)
				return
			}
		}
	}

	Component.onDestruction: Events.unSubscribeEvent("NotificationsReceived", sharesPage.__onNotificationsReceived)

	// The shares the organization received or gave: a portion of them, with the number of all the text selects
	FilterableSelectDataProvider {
		id: incomingProvider

		property int totalCount: 0

		pageSize: 50

		function executeRequest(requestId, count, offset, filter){
			sharesPage.readShares("Incoming", count, offset, filter, function(data, errorText){
				if (!data){
					incomingProvider.onRequestError(requestId, errorText, "READ_FAILED")
					return
				}

				// The answer of an outdated request is dropped by onRequestSuccess, its count here
				if (requestId === incomingProvider.__internal.requestId){
					incomingProvider.totalCount = data.totalCount ? data.totalCount : 0
				}

				incomingProvider.onRequestSuccess(requestId, sharesPage.createShareRows(data.shares))
			})
		}

		// The list has no preselection to resolve
		function executeFetchByIds(requestId, ids){
			incomingProvider.onFetchByIdsSuccess(requestId, [])
		}
	}

	FilterableSelectDataProvider {
		id: outgoingProvider

		property int totalCount: 0

		pageSize: 50

		function executeRequest(requestId, count, offset, filter){
			sharesPage.readShares("Outgoing", count, offset, filter, function(data, errorText){
				if (!data){
					outgoingProvider.onRequestError(requestId, errorText, "READ_FAILED")
					return
				}

				if (requestId === outgoingProvider.__internal.requestId){
					outgoingProvider.totalCount = data.totalCount ? data.totalCount : 0
				}

				outgoingProvider.onRequestSuccess(requestId, sharesPage.createShareRows(data.shares))
			})
		}

		function executeFetchByIds(requestId, ids){
			outgoingProvider.onFetchByIdsSuccess(requestId, [])
		}
	}

	// One portion of the shares of a direction; the callback gets the answer, or null and the error
	function readShares(direction, count, offset, text, callback){
		let request = shareRequestComp.createObject(sharesPage)
		request.done = callback

		let input = getSharesInputComp.createObject(sharesPage)
		input.m_direction = direction
		input.m_contractId = sharesPage.contractId
		input.m_text = text || ""
		input.m_offset = offset
		input.m_count = count
		request.send(input)
		input.destroy()
	}

	// The number and the name of the contract, its ID when the contract no longer lets the organizations share
	function contractTitle(share){
		let contractId = share.contractId ? String(share.contractId) : ""
		let number = share.contractNumber ? String(share.contractNumber) : ""
		let name = share.contractName ? String(share.contractName) : ""
		if (number !== "" && name !== ""){
			return number + " " + name
		}

		if (number !== "" || name !== ""){
			return number !== "" ? number : name
		}

		// The server tells the number and the name only of the contracts the space still shares under: a contract that ended
		// or no longer lets the space share is not shown as an ID
		return contractId !== "" ? qsTr("Ended or not available") : ""
	}

	function distributionText(mode, groupCount){
		if (mode === "AllMembers")
			return qsTr("All members")
		if (mode === "Groups")
			return qsTr("Groups (%1)").arg(groupCount)
		if (mode === "Undistributed")
			return qsTr("Distributors only")
		if (mode === "ContractDefault")
			return qsTr("As decided for the contract")
		return qsTr("As the product decides")
	}

	// The rows of the shares of an answer
	function createShareRows(shares){
		let rows = []
		if (shares){
			for (let i = 0; i < shares.length; i++){
				let share = shares[i]
				if (!share){
					continue
				}

				let groupIds = []
				if (share.targetGroupIds){
					for (let j = 0; j < share.targetGroupIds.length; j++){
						groupIds.push(String(share.targetGroupIds[j]))
					}
				}

				let row = {}
				row.id = String(share.id)
				row.contractId = share.contractId ? String(share.contractId) : ""
				row.contractName = sharesPage.contractTitle(share)
				row.isEffective = share.isEffective === true
				row.distributionMode = share.distributionMode ? String(share.distributionMode) : ""
				row.distribution = row.distributionMode !== "" ? sharesPage.distributionText(row.distributionMode, groupIds.length) : ""
				row.objectId = String(share.objectId)
				row.objectName = share.objectName ? String(share.objectName) : String(share.objectId)
				row.collectionId = share.collectionId ? String(share.collectionId) : ""
				row.ownerTenantName = share.ownerTenantName ? String(share.ownerTenantName) : ""
				row.targetTenantName = share.targetTenantName ? String(share.targetTenantName) : ""
				row.accessLevel = String(share.accessLevel)
				row.status = String(share.status)
				row.validUntil = share.validUntil ? ContractTexts.dateText(String(share.validUntil)) : ""
				row.validUntilValue = share.validUntil ? String(share.validUntil) : ""
				row.message = share.message ? String(share.message) : ""
				row.groupIds = groupIds
				row.access = row.accessLevel === "Edit" ? qsTr("Edit") : qsTr("View")
				let stateText = row.status === "Active" && !row.isEffective ? qsTr("Not in force") : sharesPage.stateText(row.status)
				row.state = row.validUntil !== ""
					? qsTr("%1, until %2").arg(stateText).arg(row.validUntil)
					: stateText
				rows.push(row)
			}
		}

		return rows
	}

	function stateText(status){
		if (status === "Declined")
			return qsTr("Declined")
		// A document of a user the contract with people does not bind now
		if (status === "Suspended")
			return qsTr("Suspended")
		if (status === "Pending")
			return qsTr("Pending")
		return qsTr("Active")
	}

	function setStatus(shareIds, status){
		setStatusInput.m_shareIds = shareIds
		setStatusInput.m_status = status
		setStatusSender.send(setStatusInput)
	}

	// A revoked share is gone: the other organization loses the documents, and its decisions for them
	function confirmRemoveShares(shareIds){
		if (shareIds.length > 0){
			ModalDialogManager.openDialog(confirmRevokeDialogComp, {"shareIds": shareIds})
		}
	}

	Component {
		id: confirmRevokeDialogComp

		MessageDialog {
			property var shareIds: []

			title: shareIds.length === 1 ? qsTr("Revoke the share?") : qsTr("Revoke %1 shares?").arg(shareIds.length)
			message: qsTr("The organizations lose the access to the documents at once. To give it back, the documents have to be shared again.")

			onFinished: {
				if (buttonId === Enums.yes){
					sharesPage.removeShares(shareIds)
				}
			}
		}
	}

	function removeShares(shareIds){
		removeSharesInput.m_shareIds = shareIds
		removeSharesSender.send(removeSharesInput)
	}

	function updateShares(shareIds, accessLevel, validUntil, message){
		updateSharesInput.m_shareIds = shareIds
		updateSharesInput.m_accessLevel = accessLevel
		updateSharesInput.m_validUntil = validUntil
		updateSharesInput.m_message = message
		updateSharesSender.send(updateSharesInput)
	}

	function setDistribution(shareIds, mode, groupIds){
		setDistributionInput.m_shareIds = shareIds
		setDistributionInput.m_distributionMode = mode
		setDistributionInput.m_groupIds = groupIds
		setDistributionSender.send(setDistributionInput)
	}

	function setContractDistribution(mode, groupIds){
		contractDistributionInput.m_tenantId = AuthorizationController.getTenantId()
		contractDistributionInput.m_contractId = sharesPage.contractId
		contractDistributionInput.m_distributionMode = mode
		contractDistributionInput.m_groupIds = groupIds
		sharesPage.pendingContractMode = mode
		sharesPage.pendingContractGroupIds = groupIds
		contractDistributionSender.send(contractDistributionInput)
	}

	property string pendingContractMode: ""
	property var pendingContractGroupIds: []

	function openDistributionDialog(shareIds, mode, groupIds){
		ModalDialogManager.openDialog(distributionDialogComp, {"shareIds": shareIds, "isForContract": false, "mode": mode !== "" ? mode : "ContractDefault", "groupIds": groupIds})
	}

	// The dialog shows the terms the given shares have in common: what it leaves as it is, each share keeps
	function openTermsDialog(shareIds){
		let rows = []
		let items = outgoingProvider.items || []
		for (let i = 0; i < items.length; i++){
			if (shareIds.indexOf(items[i].id) >= 0)
				rows.push(items[i])
		}

		let accessLevel = rows.length > 0 ? rows[0].accessLevel : "View"
		let message = rows.length > 0 ? rows[0].message : ""
		for (let i = 1; i < rows.length; i++){
			if (rows[i].accessLevel !== accessLevel)
				accessLevel = ""
			if (rows[i].message !== message)
				message = ""
		}

		ModalDialogManager.openDialog(termsDialogComp, {"shareRows": rows, "accessLevel": accessLevel, "message": message})
	}

	// The new terms of the shares, one request for the shares getting the same: an empty access level, a validity or
	// a message not changed leave each share its own
	function termsUpdates(rows, accessLevel, isValidityChanged, validUntil, isMessageChanged, message){
		let updates = []
		let keys = []
		for (let i = 0; i < rows.length; i++){
			let rowAccessLevel = accessLevel !== "" ? accessLevel : rows[i].accessLevel
			let rowValidUntil = isValidityChanged ? validUntil : rows[i].validUntilValue
			let rowMessage = isMessageChanged ? message : rows[i].message
			let key = rowAccessLevel + "\n" + rowValidUntil + "\n" + rowMessage
			let index = keys.indexOf(key)
			if (index < 0){
				keys.push(key)
				updates.push({"shareIds": [], "accessLevel": rowAccessLevel, "validUntil": rowValidUntil, "message": rowMessage})
				index = updates.length - 1
			}

			updates[index].shareIds.push(rows[i].id)
		}

		return updates
	}

	// The page of a collection has the ID of the collection; the type of the document completes the path
	function openDocument(row, readOnly){
		sharesPage.pendingOpenRow = row
		sharesPage.pendingOpenReadOnly = readOnly
		getObjectTypeIdInput.m_collectionId = row.collectionId
		getObjectTypeIdInput.m_objectId = row.objectId
		getObjectTypeIdSender.send(getObjectTypeIdInput)
	}

	property var pendingOpenRow: null
	property bool pendingOpenReadOnly: false

	// The document gets the widest column, the state holds its day, the menu button a fixed one, the other columns share the rest
	function setColumnWidths(table){
		table.setWidth()
		let documentIndex = table.getHeaderIndex("objectName")
		let stateIndex = table.getHeaderIndex("state")
		let accessIndex = table.getHeaderIndex("access")
		let actionsIndex = table.getHeaderIndex("actions")
		if (documentIndex < 0 || stateIndex < 0 || accessIndex < 0 || actionsIndex < 0
				|| table.widthDecorator.getItemsCount() <= Math.max(documentIndex, stateIndex, accessIndex, actionsIndex)){
			return
		}

		table.widthDecorator.setData("WidthPercent", 27, documentIndex)
		table.widthDecorator.setData("WidthPercent", 19, stateIndex)
		table.widthDecorator.setData("WidthPercent", 7, accessIndex)
		table.widthDecorator.setData("Width", Style.controlHeightM + Style.marginM, actionsIndex)
		table.widthDecorator.setData("WidthPercent", -1, actionsIndex)
		table.setWidth()
	}

	// The rows the lists take as they are: the cells read the fields they need
	function createRow(item){
		return item
	}

	property var menuRow: null

	// The actions of a share: the owner changes or revokes it, the receiver distributes, declines or accepts it
	function shareActionIds(row, incoming){
		if (!incoming)
			return ["Terms", "Revoke"]
		if (row.status === "Active")
			return ["Distribution", "Decline"]
		// A document of a user comes back by itself once the user is bound again; until then it can only be refused
		if (row.status === "Suspended")
			return ["Decline"]
		return ["Accept"]
	}

	function shareActionName(actionId){
		if (actionId === "Terms")
			return qsTr("Change access...")
		if (actionId === "Revoke")
			return qsTr("Revoke")
		if (actionId === "Distribution")
			return qsTr("Who sees it...")
		if (actionId === "Decline")
			return qsTr("Decline")
		return qsTr("Accept")
	}

	function showShareActions(row, incoming, menuX, menuY){
		sharesPage.menuRow = row
		shareActionsModel.clear()
		let actionIds = sharesPage.shareActionIds(row, incoming)
		for (let i = 0; i < actionIds.length; i++){
			shareActionsModel.append({"id": actionIds[i], "name": sharesPage.shareActionName(actionIds[i]), "icon": "", "isEnabled": true})
		}

		ModalDialogManager.openDialog(shareActionsPopupComp, {"x": menuX, "y": menuY, "model": shareActionsModel})
	}

	function runShareAction(commandId){
		let row = sharesPage.menuRow
		if (!row){
			return
		}

		if (commandId === "Distribution"){
			sharesPage.openDistributionDialog([row.id], row.distributionMode, row.groupIds)
		}
		else if (commandId === "Decline"){
			sharesPage.setStatus([row.id], "Declined")
		}
		else if (commandId === "Accept"){
			sharesPage.setStatus([row.id], "Active")
		}
		else if (commandId === "Terms"){
			sharesPage.openTermsDialog([row.id])
		}
		else if (commandId === "Revoke"){
			sharesPage.confirmRemoveShares([row.id])
		}
	}

	ListModel {
		id: shareActionsModel
	}

	Component {
		id: shareActionsPopupComp

		PopupMenuDialog {
			onFinished: {
				sharesPage.runShareAction(commandId)
			}
		}
	}

	// The lists, the search box and the header share one centered column
	readonly property int contentWidth: Math.min(sharesPage.width - 2 * Style.marginXL, Style.contentWidthMax)
	property bool showIncoming: !sharesPage.isPersonal
	readonly property var checkedIncomingIds: incomingList.selectionManager ? incomingList.selectionManager.selectedIds : []
	readonly property var checkedOutgoingIds: outgoingList.selectionManager ? outgoingList.selectionManager.selectedIds : []

	// The commands of the toolbar act on the checked rows whose state allows them, as the menu of a row does
	readonly property var distributableIncomingIds: sharesPage.checkedIncomingIdsFor("Distribution", sharesPage.checkedIncomingIds, incomingProvider.items)
	readonly property var acceptableIncomingIds: sharesPage.checkedIncomingIdsFor("Accept", sharesPage.checkedIncomingIds, incomingProvider.items)
	readonly property var declinableIncomingIds: sharesPage.checkedIncomingIdsFor("Decline", sharesPage.checkedIncomingIds, incomingProvider.items)

	function checkedIncomingIdsFor(actionId, checkedIds, rows){
		let ids = []
		if (!rows)
			return ids

		for (let i = 0; i < rows.length; i++){
			if (checkedIds.indexOf(rows[i].id) >= 0 && sharesPage.shareActionIds(rows[i], true).indexOf(actionId) >= 0)
				ids.push(rows[i].id)
		}

		return ids
	}

	Timer {
		id: columnWidthsTimer
		interval: 0
		repeat: false

		onTriggered: {
			sharesPage.setColumnWidths(incomingList.table)
			sharesPage.setColumnWidths(outgoingList.table)
		}
	}

	Column {
		id: headerColumn

		anchors.top: parent.top
		anchors.topMargin: Style.marginXL
		anchors.horizontalCenter: parent.horizontalCenter
		width: sharesPage.contentWidth
		spacing: Style.marginM

		BaseText {
			objectName: "PageTitle"
			visible: sharesPage.title !== ""
			text: sharesPage.title
			font.pixelSize: Style.fontSizeXL
			font.bold: true
			color: Style.textColor
		}

		BaseText {
			width: parent.width
			visible: sharesPage.errorText !== ""
			text: sharesPage.errorText
			color: Style.errorTextColor
			wrapMode: Text.WordWrap
		}

		SegmentedButton {
			height: Style.controlHeightM
			visible: !sharesPage.isPersonal
			isExclusive: true

			Button {
				checkable: true
				checked: true
				text: qsTr("Received (%1)").arg(incomingProvider.totalCount)
				widthFromDecorator: true
				heightFromDecorator: true
			}

			Button {
				checkable: true
				checked: false
				text: qsTr("Shared by us (%1)").arg(outgoingProvider.totalCount)
				widthFromDecorator: true
				heightFromDecorator: true
			}

			onClicked: {
				sharesPage.showIncoming = index === 0
			}
		}

		BaseText {
			width: parent.width
			text: sharesPage.showIncoming
				? qsTr("Documents other organizations and users share with yours under contracts. Your members see them within their own permissions, as far as your organization gives them.")
				: sharesPage.isPersonal
					? qsTr("Documents you share with organizations under your contracts with them.")
					: qsTr("Documents your organization shares with other organizations under contracts.")
			color: Style.inactiveTextColor
			font.pixelSize: Style.fontSizeS
			wrapMode: Text.WordWrap
		}

		// Within a contract: who of the organization sees the documents received under it
		Rectangle {
			width: parent.width
			height: Style.controlHeightM + 2 * Style.marginS
			visible: sharesPage.contractId !== "" && sharesPage.showIncoming
			radius: Style.radiusM
			color: Style.alternateBaseColor
			border.width: 1
			border.color: Style.borderColor

			BaseText {
				anchors.left: parent.left
				anchors.leftMargin: Style.marginM
				anchors.right: contractDistributionButton.left
				anchors.rightMargin: Style.marginM
				anchors.verticalCenter: parent.verticalCenter
				text: qsTr("Received under this contract are seen by: %1").arg(sharesPage.distributionText(sharesPage.contractDistributionMode, sharesPage.contractGroupIds.length))
				elide: Text.ElideRight
			}

			Button {
				id: contractDistributionButton
				anchors.right: parent.right
				anchors.rightMargin: Style.marginS
				anchors.verticalCenter: parent.verticalCenter
				text: qsTr("Change...")
				onClicked: {
					ModalDialogManager.openDialog(distributionDialogComp, {"shareIds": [], "isForContract": true, "mode": sharesPage.contractDistributionMode, "groupIds": sharesPage.contractGroupIds})
				}
			}
		}
	}

	SimpleCollectionTable {
		id: incomingList
		objectName: "IncomingSharesList"

		anchors.top: headerColumn.bottom
		anchors.left: parent.left
		anchors.right: parent.right
		anchors.bottom: parent.bottom
		anchors.bottomMargin: Style.marginXL
		visible: sharesPage.showIncoming
		canMoveColumns: true
		actionHandler: sharesPage
		model: incomingProvider.items
		initialLoading: incomingProvider.isInitialLoading
		loadingMore: incomingProvider.isPageLoading
		errorMessage: incomingProvider.error ? (incomingProvider.error.message || qsTr("Could not load the documents")) : ""
		columnIds: sharesPage.contractId !== ""
			? ["objectName", "ownerTenantName", "access", "distribution", "state", "actions"]
			: ["objectName", "ownerTenantName", "contractName", "access", "distribution", "state", "actions"]
		columnNames: sharesPage.contractId !== ""
			? [qsTr("Document"), qsTr("From"), qsTr("Access"), qsTr("Seen by"), qsTr("State"), ""]
			: [qsTr("Document"), qsTr("From"), qsTr("Contract"), qsTr("Access"), qsTr("Seen by"), qsTr("State"), ""]
		columnDelegateIds: ["objectName", "actions"]
		columnDelegateComponents: [incomingDocumentCellComp, incomingActionsCellComp]
		emptyText: incomingList.filterText !== "" ? qsTr("No documents match the filter") : qsTr("No documents are shared with this organization")
		filterPlaceholder: qsTr("Search by document or organization...")
		filterRightInset: incomingCommands.width + Style.marginL

		onFilterRequested: {
			incomingProvider.fetch(text)
		}

		onLoadMoreRequested: {
			incomingProvider.fetchMore()
		}

		onRetryRequested: {
			incomingProvider.retry()
		}

		Component.onCompleted: {
			columnWidthsTimer.restart()
		}
	}

	// The commands of the checked rows, on the line of the search box
	Row {
		id: incomingCommands

		anchors.top: incomingList.top
		anchors.topMargin: Style.marginM + (Style.controlHeightM - incomingCommands.height) / 2
		anchors.right: headerColumn.right
		spacing: Style.marginL
		visible: sharesPage.showIncoming

		Text {
			text: qsTr("Who sees them...")
			font.pixelSize: Style.fontSizeM
			font.bold: true
			color: sharesPage.distributableIncomingIds.length > 0 ? Style.linkColor : Style.inactiveTextColor
			opacity: sharesPage.distributableIncomingIds.length > 0 ? 1.0 : 0.5

			ClickArea {
				anchors.fill: parent
				anchors.margins: -Style.spacingXS
				enabled: sharesPage.distributableIncomingIds.length > 0
				onClicked: {
					sharesPage.openDistributionDialog(sharesPage.distributableIncomingIds.slice(), "ContractDefault", [])
				}
			}
		}

		Text {
			text: qsTr("Accept")
			font.pixelSize: Style.fontSizeM
			font.bold: true
			color: sharesPage.acceptableIncomingIds.length > 0 ? Style.linkColor : Style.inactiveTextColor
			opacity: sharesPage.acceptableIncomingIds.length > 0 ? 1.0 : 0.5

			ClickArea {
				anchors.fill: parent
				anchors.margins: -Style.spacingXS
				enabled: sharesPage.acceptableIncomingIds.length > 0
				onClicked: {
					sharesPage.setStatus(sharesPage.acceptableIncomingIds.slice(), "Active")
				}
			}
		}

		Text {
			text: qsTr("Decline")
			font.pixelSize: Style.fontSizeM
			font.bold: true
			color: sharesPage.declinableIncomingIds.length > 0 ? Style.errorColor : Style.inactiveTextColor
			opacity: sharesPage.declinableIncomingIds.length > 0 ? 1.0 : 0.5

			ClickArea {
				anchors.fill: parent
				anchors.margins: -Style.spacingXS
				enabled: sharesPage.declinableIncomingIds.length > 0
				onClicked: {
					sharesPage.setStatus(sharesPage.declinableIncomingIds.slice(), "Declined")
				}
			}
		}
	}

	SimpleCollectionTable {
		id: outgoingList
		objectName: "OutgoingSharesList"

		anchors.top: headerColumn.bottom
		anchors.left: parent.left
		anchors.right: parent.right
		anchors.bottom: parent.bottom
		anchors.bottomMargin: Style.marginXL
		visible: !sharesPage.showIncoming
		canMoveColumns: true
		actionHandler: sharesPage
		model: outgoingProvider.items
		initialLoading: outgoingProvider.isInitialLoading
		loadingMore: outgoingProvider.isPageLoading
		errorMessage: outgoingProvider.error ? (outgoingProvider.error.message || qsTr("Could not load the documents")) : ""
		columnIds: sharesPage.contractId !== ""
			? ["objectName", "targetTenantName", "access", "state", "actions"]
			: ["objectName", "targetTenantName", "contractName", "access", "state", "actions"]
		columnNames: sharesPage.contractId !== ""
			? [qsTr("Document"), qsTr("To"), qsTr("Access"), qsTr("State"), ""]
			: [qsTr("Document"), qsTr("To"), qsTr("Contract"), qsTr("Access"), qsTr("State"), ""]
		columnDelegateIds: ["objectName", "actions"]
		columnDelegateComponents: [outgoingDocumentCellComp, outgoingActionsCellComp]
		emptyText: outgoingList.filterText !== "" ? qsTr("No documents match the filter") : sharesPage.isPersonal ? qsTr("You share no documents") : qsTr("This organization shares no documents")
		filterPlaceholder: qsTr("Search by document or organization...")
		filterRightInset: outgoingCommands.width + Style.marginL

		onFilterRequested: {
			outgoingProvider.fetch(text)
		}

		onLoadMoreRequested: {
			outgoingProvider.fetchMore()
		}

		onRetryRequested: {
			outgoingProvider.retry()
		}

		Component.onCompleted: {
			columnWidthsTimer.restart()
		}
	}

	Row {
		id: outgoingCommands

		anchors.top: outgoingList.top
		anchors.topMargin: Style.marginM + (Style.controlHeightM - outgoingCommands.height) / 2
		anchors.right: headerColumn.right
		spacing: Style.marginL
		visible: !sharesPage.showIncoming

		Text {
			text: qsTr("Change access...")
			font.pixelSize: Style.fontSizeM
			font.bold: true
			color: sharesPage.checkedOutgoingIds.length > 0 ? Style.linkColor : Style.inactiveTextColor
			opacity: sharesPage.checkedOutgoingIds.length > 0 ? 1.0 : 0.5

			ClickArea {
				anchors.fill: parent
				anchors.margins: -Style.spacingXS
				enabled: sharesPage.checkedOutgoingIds.length > 0
				onClicked: {
					sharesPage.openTermsDialog(sharesPage.checkedOutgoingIds.slice())
				}
			}
		}

		Text {
			text: qsTr("Revoke")
			font.pixelSize: Style.fontSizeM
			font.bold: true
			color: sharesPage.checkedOutgoingIds.length > 0 ? Style.errorColor : Style.inactiveTextColor
			opacity: sharesPage.checkedOutgoingIds.length > 0 ? 1.0 : 0.5

			ClickArea {
				anchors.fill: parent
				anchors.margins: -Style.spacingXS
				enabled: sharesPage.checkedOutgoingIds.length > 0
				onClicked: {
					sharesPage.confirmRemoveShares(sharesPage.checkedOutgoingIds.slice())
				}
			}
		}
	}

	Component {
		id: incomingDocumentCellComp

		TableCellDelegateBase {
			id: incomingDocumentCell
			readonly property var rowData: incomingDocumentCell.getRowData()
			readonly property bool canOpen: incomingDocumentCell.rowData ? incomingDocumentCell.rowData.status === "Active" : false

			BaseText {
				id: incomingNameText
				anchors.verticalCenter: parent.verticalCenter
				anchors.left: parent.left
				anchors.leftMargin: Style.marginM
				width: Math.min(implicitWidth, parent.width - 2 * Style.marginM)
				text: incomingDocumentCell.rowData ? incomingDocumentCell.rowData.objectName : ""
				font.underline: incomingLinkArea.containsMouse && incomingDocumentCell.canOpen
				color: incomingDocumentCell.canOpen ? Style.linkColor : Style.textColor
				elide: Text.ElideRight

				ClickArea {
					id: incomingLinkArea
					anchors.fill: parent
					anchors.margins: -Style.spacingXS
					enabled: incomingDocumentCell.canOpen
					onClicked: {
						sharesPage.openDocument(incomingDocumentCell.rowData, incomingDocumentCell.rowData.accessLevel !== "Edit")
					}
				}
			}

			// The note of who shared the document
			BaseText {
				objectName: "ShareMessageText"
				anchors.verticalCenter: parent.verticalCenter
				anchors.left: incomingNameText.right
				anchors.leftMargin: Style.marginM
				anchors.right: parent.right
				anchors.rightMargin: Style.marginM
				text: incomingDocumentCell.rowData ? incomingDocumentCell.rowData.message : ""
				color: Style.inactiveTextColor
				elide: Text.ElideRight

				MouseArea {
					id: messageMouseArea
					anchors.fill: parent
					acceptedButtons: Qt.NoButton
				}

				TooltipArea {
					anchors.fill: parent
					text: incomingDocumentCell.rowData ? incomingDocumentCell.rowData.message : ""
					mouseArea: messageMouseArea
				}
			}
		}
	}

	Component {
		id: incomingActionsCellComp

		TableCellDelegateBase {
			id: incomingActionsCell
			readonly property var rowData: incomingActionsCell.getRowData()

			ToolButton {
				id: incomingActionsButton
				objectName: "ShareActionsButton"
				anchors.centerIn: parent
				visible: incomingActionsCell.rowData !== null && incomingActionsCell.rowData !== undefined
				// Only the selected row has a Tab stop: the arrow keys move the selection
				activeFocusOnTab: incomingActionsCell.rowDelegate !== null && incomingActionsCell.rowDelegate.selected
				tooltipText: qsTr("Actions")
				iconSource: "qrc:/" + Style.getIconPath("Icons/More", Icon.State.On, Icon.Mode.Normal)
				decorator: Component {
					ToolButtonDecorator {
						color: "transparent"
						icon.width: Style.iconSizeXS
					}
				}

				onClicked: {
					// The menu ends at the button, so it stays inside the window at the right edge
					let point = incomingActionsButton.mapToItem(null, incomingActionsButton.width - Style.sizeHintXXS, incomingActionsButton.height)
					sharesPage.showShareActions(incomingActionsCell.rowData, true, point.x, point.y)
				}
			}
		}
	}

	Component {
		id: outgoingDocumentCellComp

		TableCellDelegateBase {
			id: outgoingDocumentCell
			readonly property var rowData: outgoingDocumentCell.getRowData()

			BaseText {
				anchors.verticalCenter: parent.verticalCenter
				anchors.left: parent.left
				anchors.leftMargin: Style.marginM
				width: Math.min(implicitWidth, parent.width - 2 * Style.marginM)
				text: outgoingDocumentCell.rowData ? outgoingDocumentCell.rowData.objectName : ""
				font.underline: outgoingLinkArea.containsMouse
				color: Style.linkColor
				elide: Text.ElideRight

				ClickArea {
					id: outgoingLinkArea
					anchors.fill: parent
					anchors.margins: -Style.spacingXS
					onClicked: {
						sharesPage.openDocument(outgoingDocumentCell.rowData, false)
					}
				}
			}
		}
	}

	Component {
		id: outgoingActionsCellComp

		TableCellDelegateBase {
			id: outgoingActionsCell
			readonly property var rowData: outgoingActionsCell.getRowData()

			ToolButton {
				id: outgoingActionsButton
				objectName: "ShareActionsButton"
				anchors.centerIn: parent
				visible: outgoingActionsCell.rowData !== null && outgoingActionsCell.rowData !== undefined
				activeFocusOnTab: outgoingActionsCell.rowDelegate !== null && outgoingActionsCell.rowDelegate.selected
				tooltipText: qsTr("Actions")
				iconSource: "qrc:/" + Style.getIconPath("Icons/More", Icon.State.On, Icon.Mode.Normal)
				decorator: Component {
					ToolButtonDecorator {
						color: "transparent"
						icon.width: Style.iconSizeXS
					}
				}

				onClicked: {
					let point = outgoingActionsButton.mapToItem(null, outgoingActionsButton.width - Style.sizeHintXXS, outgoingActionsButton.height)
					sharesPage.showShareActions(outgoingActionsCell.rowData, false, point.x, point.y)
				}
			}
		}
	}

	// Who of the organization sees received documents: the checked shares, or the documents of the contract
	Component {
		id: distributionDialogComp

		Dialog {
			id: distributionDialog

			width: Style.sizeHintM
			title: distributionDialog.isForContract ? qsTr("Documents received under the contract") : qsTr("Who sees the documents")

			property var shareIds: []
			property bool isForContract: false
			property string mode: ""
			property var groupIds: []
			property var selectedGroupIds: []
			property int modeIndex: 0

			Component.onCompleted: {
				addButton(Enums.ok, qsTr("Save"), true)
				addButton(Enums.cancel, qsTr("Cancel"), true)
			}

			onStarted: {
				let selectedIds = []
				for (let i = 0; distributionDialog.groupIds && i < distributionDialog.groupIds.length; i++){
					selectedIds.push(String(distributionDialog.groupIds[i]))
				}

				distributionDialog.selectedGroupIds = selectedIds

				let modes = []
				if (distributionDialog.isForContract){
					modes.push({"id": "Product", "name": sharesPage.distributionText("", 0)})
				}
				else{
					modes.push({"id": "ContractDefault", "name": sharesPage.distributionText("ContractDefault", 0)})
				}

				modes.push({"id": "AllMembers", "name": qsTr("All members")})
				modes.push({"id": "Groups", "name": qsTr("Some groups")})
				modes.push({"id": "Undistributed", "name": qsTr("Distributors only")})
				let selectedIndex = modeChoices.fill(modes, "id", "name", distributionDialog.mode !== "" ? distributionDialog.mode : "Product")
				distributionDialog.modeIndex = selectedIndex >= 0 ? selectedIndex : 0
				distributionDialog.mode = modeChoices.idAt(distributionDialog.modeIndex)
			}

			onFinished: {
				if (buttonId != Enums.ok){
					return
				}

				let groupIds = distributionDialog.mode === "Groups" ? distributionDialog.selectedGroupIds : []
				if (distributionDialog.isForContract){
					sharesPage.setContractDistribution(distributionDialog.mode === "Product" ? "" : distributionDialog.mode, groupIds)
				}
				else{
					sharesPage.setDistribution(distributionDialog.shareIds, distributionDialog.mode, groupIds)
				}
			}

			ChoiceModel {
				id: modeChoices
			}

			contentComp: Component {
				Item {
					width: distributionDialog.width
					height: distributionColumn.height + 2 * Style.marginXL

					Column {
						id: distributionColumn

						anchors.top: parent.top
						anchors.topMargin: Style.marginXL
						anchors.left: parent.left
						anchors.leftMargin: Style.marginXL
						anchors.right: parent.right
						anchors.rightMargin: Style.marginXL
						spacing: Style.marginM

						BaseText {
							width: parent.width
							text: distributionDialog.isForContract
								? qsTr("The documents shared with your organization under the contract follow this decision, unless it was decided for a document itself.")
								: qsTr("Distributors are the members allowed to distribute the received documents.")
							color: Style.inactiveTextColor
							wrapMode: Text.WordWrap
						}

						ComboBox {
							id: modeCb

							width: parent.width
							height: Style.controlHeightM
							model: modeChoices
							currentIndex: distributionDialog.modeIndex

							onCurrentIndexChanged: {
								distributionDialog.mode = modeChoices.idAt(modeCb.currentIndex)
							}
						}

						GqlBasedItemSelectElementView {
							id: groupsSelectView

							width: parent.width
							visible: distributionDialog.mode === "Groups"
							collectionId: "Groups"
							label: qsTr("Groups")
							addButtonText: qsTr("Add Group")

							// The groups given to the dialog. The content may be made before the dialog gets its properties: it takes them when they come
							function showGivenGroups(){
								let items = []
								for (let i = 0; distributionDialog.groupIds && i < distributionDialog.groupIds.length; i++){
									items.push({"id": String(distributionDialog.groupIds[i]), "name": ""})
								}

								groupsSelectView.items = items
							}

							Component.onCompleted: {
								groupsSelectView.showGivenGroups()
							}

							Connections {
								target: distributionDialog

								function onGroupIdsChanged(){
									groupsSelectView.showGivenGroups()
								}
							}

							onSelectionChanged: {
								let ids = []
								for (let i = 0; i < groupsSelectView.items.length; i++){
									ids.push(groupsSelectView.items[i].id)
								}

								distributionDialog.selectedGroupIds = ids
							}
						}
					}
				}
			}
		}
	}

	// The terms the owner gives: the access level, the validity and the message of the checked shares
	Component {
		id: termsDialogComp

		Dialog {
			id: termsDialog

			width: Style.sizeHintM
			title: qsTr("Access to the documents")

			property var shareRows: []
			// Empty while the shares have different levels and none is chosen
			property string accessLevel: "View"
			// Negative: the validity stays as it is
			property int expirationDays: -1
			property string message: ""
			property bool isMessageChanged: false

			Component.onCompleted: {
				addButton(Enums.ok, qsTr("Save"), true)
				addButton(Enums.cancel, qsTr("Cancel"), true)
			}

			onFinished: {
				if (buttonId != Enums.ok){
					return
				}

				let validUntil = ""
				if (termsDialog.expirationDays > 0){
					let date = new Date()
					date.setDate(date.getDate() + termsDialog.expirationDays)
					validUntil = date.toISOString()
				}

				let updates = sharesPage.termsUpdates(termsDialog.shareRows, termsDialog.accessLevel, termsDialog.expirationDays >= 0, validUntil,
							termsDialog.isMessageChanged, termsDialog.message.trim())
				for (let i = 0; i < updates.length; i++){
					sharesPage.updateShares(updates[i].shareIds, updates[i].accessLevel, updates[i].validUntil, updates[i].message)
				}
			}

			contentComp: Component {
				Item {
					width: termsDialog.width
					height: termsColumn.height + 2 * Style.marginXL

					Column {
						id: termsColumn

						anchors.top: parent.top
						anchors.topMargin: Style.marginXL
						anchors.left: parent.left
						anchors.leftMargin: Style.marginXL
						anchors.right: parent.right
						anchors.rightMargin: Style.marginXL
						spacing: Style.marginM

						SegmentedButton {
							height: Style.controlHeightM
							isExclusive: true

							Button {
								checkable: true
								checked: termsDialog.accessLevel === "View"
								text: qsTr("Can view")
								widthFromDecorator: true
								heightFromDecorator: true
							}

							Button {
								checkable: true
								checked: termsDialog.accessLevel === "Edit"
								text: qsTr("Can edit")
								widthFromDecorator: true
								heightFromDecorator: true
							}

							onClicked: {
								termsDialog.accessLevel = index === 1 ? "Edit" : "View"
							}
						}

						ComboBox {
							id: termsExpirationCb

							width: Style.sizeHintXXS
							height: Style.controlHeightM
							model: termsExpirationModel
							currentIndex: 0

							onCurrentIndexChanged: {
								termsDialog.expirationDays = Number(termsExpirationModel.getData("id", termsExpirationCb.currentIndex))
							}
						}

						CustomTextField {
							id: termsMessageInput

							objectName: "TermsMessageInput"
							width: parent.width
							height: Style.controlHeightM
							placeHolderText: qsTr("Optional note for the organizations")

							Component.onCompleted: {
								termsMessageInput.text = termsDialog.message
							}

							onTextEdited: {
								termsDialog.isMessageChanged = true
								termsDialog.message = termsMessageInput.text
							}

							// The dialog manager gives the message of the shares after the field is created
							Connections {
								target: termsDialog

								function onMessageChanged(){
									if (!termsDialog.isMessageChanged){
										termsMessageInput.text = termsDialog.message
									}
								}
							}
						}
					}
				}
			}
		}
	}

	TreeItemModel {
		id: termsExpirationModel

		Component.onCompleted: {
			let index = termsExpirationModel.insertNewItem()
			termsExpirationModel.setData("id", "-1", index)
			termsExpirationModel.setData("name", qsTr("Validity as it is"), index)

			index = termsExpirationModel.insertNewItem()
			termsExpirationModel.setData("id", "0", index)
			termsExpirationModel.setData("name", qsTr("Never expires"), index)

			index = termsExpirationModel.insertNewItem()
			termsExpirationModel.setData("id", "7", index)
			termsExpirationModel.setData("name", qsTr("In 7 days"), index)

			index = termsExpirationModel.insertNewItem()
			termsExpirationModel.setData("id", "30", index)
			termsExpirationModel.setData("name", qsTr("In 30 days"), index)

			index = termsExpirationModel.insertNewItem()
			termsExpirationModel.setData("id", "90", index)
			termsExpirationModel.setData("name", qsTr("In 90 days"), index)
		}
	}

	Component {
		id: getSharesInputComp

		GetOrganizationDocumentSharesInput {
		}
	}

	// One request for a portion of the shares: the answer goes to its own callback
	Component {
		id: shareRequestComp

		GqlSdlRequestSender {
			id: shareRequest

			property var done: null

			gqlCommandId: ImtbaseDocumentSharesSdlCommandIds.s_getOrganizationDocumentShares

			function finish(data, errorText){
				let callback = shareRequest.done
				if (!callback){
					return
				}

				shareRequest.done = null
				shareRequest.destroy()
				callback(data, errorText)
			}

			function onResult(data){
				if (!data || (data.errorMessage && data.errorMessage !== "")){
					shareRequest.finish(null, data && data.errorMessage ? String(data.errorMessage) : qsTr("Could not load the documents"))
					return
				}

				shareRequest.finish(data, "")
			}

			function onError(message, type){
				shareRequest.finish(null, message || qsTr("Could not load the documents"))
			}

			onFinished: {
				if (status < 0){
					shareRequest.finish(null, qsTr("Could not load the documents"))
				}
			}
		}
	}

	UpdateDocumentSharesInput {
		id: updateSharesInput
	}

	GqlSdlRequestSender {
		id: updateSharesSender

		gqlCommandId: ImtbaseDocumentSharesSdlCommandIds.s_updateDocumentShares
		requestType: 1

		sdlObjectComp: Component {
			UpdateDocumentSharesPayload {
				onFinished: {
					if (m_errorMessage && m_errorMessage !== ""){
						sharesPage.errorText = m_errorMessage
					}

					sharesPage.updateModel()
				}
			}
		}

		function onError(message, type){
			sharesPage.errorText = message
		}
	}

	SetDocumentShareDistributionInput {
		id: setDistributionInput
	}

	GqlSdlRequestSender {
		id: setDistributionSender

		gqlCommandId: ImtbaseDocumentSharesSdlCommandIds.s_setDocumentShareDistribution
		requestType: 1

		sdlObjectComp: Component {
			SetDocumentShareDistributionPayload {
				onFinished: {
					sharesPage.updateModel()
				}
			}
		}

		function onError(message, type){
			sharesPage.errorText = message
		}
	}

	SetContractDocumentDistributionInput {
		id: contractDistributionInput
	}

	GqlSdlRequestSender {
		id: contractDistributionSender

		gqlCommandId: ImtauthContractsSdlCommandIds.s_setContractDocumentDistribution
		requestType: 1

		function onResult(data){
			if (!data || !data.success){
				sharesPage.errorText = data && data.errorMessage ? data.errorMessage : qsTr("The decision could not be stored")
				return
			}

			sharesPage.contractDistributionMode = sharesPage.pendingContractMode
			sharesPage.contractGroupIds = sharesPage.pendingContractGroupIds
			sharesPage.updateModel()
		}

		function onError(message, type){
			sharesPage.errorText = message
		}
	}

	GetObjectTypeIdInput {
		id: getObjectTypeIdInput
	}

	GqlSdlRequestSender {
		id: getObjectTypeIdSender

		gqlCommandId: ImtbaseImtCollectionSdlCommandIds.s_getObjectTypeId

		sdlObjectComp: Component {
			GetObjectTypeIdPayload {
				onFinished: {
					let row = sharesPage.pendingOpenRow
					if (!row || !m_typeId || String(m_typeId) === ""){
						return
					}

					NavigationController.navigate(row.collectionId + "/" + String(m_typeId) + "/" + row.objectId, {"readOnly": sharesPage.pendingOpenReadOnly})
				}
			}
		}

		function onError(message, type){
			sharesPage.errorText = message
		}
	}

	SetDocumentSharesStatusInput {
		id: setStatusInput
	}

	GqlSdlRequestSender {
		id: setStatusSender

		gqlCommandId: ImtbaseDocumentSharesSdlCommandIds.s_setDocumentSharesStatus
		requestType: 1

		sdlObjectComp: Component {
			SetDocumentSharesStatusPayload {
				onFinished: {
					sharesPage.updateModel()
				}
			}
		}

		function onError(message, type){
			sharesPage.errorText = message
		}
	}

	RemoveOrganizationDocumentSharesInput {
		id: removeSharesInput
	}

	GqlSdlRequestSender {
		id: removeSharesSender

		gqlCommandId: ImtbaseDocumentSharesSdlCommandIds.s_removeOrganizationDocumentShares
		requestType: 1

		sdlObjectComp: Component {
			RemoveOrganizationDocumentSharesPayload {
				onFinished: {
					sharesPage.updateModel()
				}
			}
		}

		function onError(message, type){
			sharesPage.errorText = message
		}
	}
}
