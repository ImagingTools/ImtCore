// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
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
 */
Item {
	id: sharesPage

	// The shares of this contract only; empty for every contract
	property string contractId: ""
	// The records of the organization for the contract, for its decision about the received documents
	property var privateInfo: null

	property var incomingShares: []
	property var outgoingShares: []
	property var contractNames: ({})
	property var checkedIncomingIds: []
	property var checkedOutgoingIds: []
	property string errorText: ""

	// The decision of the organization for the contract: a distribution mode, empty when the product decides
	property string contractDistributionMode: sharesPage.privateInfo && sharesPage.privateInfo.documentDistributionMode ? String(sharesPage.privateInfo.documentDistributionMode) : ""
	property var contractGroupIds: sharesPage.privateInfo && sharesPage.privateInfo.documentGroupIds ? sharesPage.privateInfo.documentGroupIds : []

	Component.onCompleted: {
		sharesPage.loadContracts()
		sharesPage.updateModel()
	}

	function updateModel(){
		getIncomingInput.m_direction = "Incoming"
		getIncomingInput.m_contractId = sharesPage.contractId
		getIncomingSender.send(getIncomingInput)

		getOutgoingInput.m_direction = "Outgoing"
		getOutgoingInput.m_contractId = sharesPage.contractId
		getOutgoingSender.send(getOutgoingInput)
	}

	function loadContracts(){
		getContractsInput.m_tenantId = AuthorizationController.getTenantId()
		getContractsSender.send(getContractsInput)
	}

	function contractName(contractId){
		return sharesPage.contractNames[contractId] ? sharesPage.contractNames[contractId] : contractId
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

	// The ids of the checked rows of a table
	function checkedIds(table, rows){
		let ids = []
		let indexes = table.getCheckedItems()
		for (let i = 0; i < indexes.length; i++){
			if (indexes[i] >= 0 && indexes[i] < rows.length){
				ids.push(rows[indexes[i]].id)
			}
		}

		return ids
	}

	function createShareRows(shares){
		let rows = []
		if (shares){
			for (let i = 0; i < shares.count; i++){
				let share = shares.get(i).item
				if (!share){
					continue
				}

				let groupIds = []
				if (share.m_targetGroupIds){
					for (let j = 0; j < share.m_targetGroupIds.length; j++){
						groupIds.push(String(share.m_targetGroupIds[j]))
					}
				}

				let row = {}
				row.id = String(share.m_id)
				row.contractId = share.m_contractId ? String(share.m_contractId) : ""
				row.contractName = sharesPage.contractName(row.contractId)
				row.isEffective = share.m_isEffective === true
				row.distributionMode = share.m_distributionMode ? String(share.m_distributionMode) : ""
				row.distribution = row.distributionMode !== "" ? sharesPage.distributionText(row.distributionMode, groupIds.length) : ""
				row.objectId = String(share.m_objectId)
				row.objectName = share.m_objectName ? String(share.m_objectName) : String(share.m_objectId)
				row.collectionId = share.m_collectionId ? String(share.m_collectionId) : ""
				row.ownerTenantName = share.m_ownerTenantName ? String(share.m_ownerTenantName) : ""
				row.targetTenantName = share.m_targetTenantName ? String(share.m_targetTenantName) : ""
				row.accessLevel = String(share.m_accessLevel)
				row.status = String(share.m_status)
				row.validUntil = share.m_validUntil ? String(share.m_validUntil).substring(0, 10) : ""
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

	function openTermsDialog(shareIds, accessLevel){
		ModalDialogManager.openDialog(termsDialogComp, {"shareIds": shareIds, "accessLevel": accessLevel})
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

	// The document gets the widest column, the menu button a fixed one, the other columns share the rest
	function setColumnWidths(table, headers){
		table.setWidth()
		let documentIndex = headers.getHeaderIndex("objectName")
		let actionsIndex = headers.getHeaderIndex("actions")
		if (documentIndex < 0 || actionsIndex < 0 || table.widthDecorator.getItemsCount() <= Math.max(documentIndex, actionsIndex)){
			return
		}

		table.widthDecorator.setData("WidthPercent", 40, documentIndex)
		table.widthDecorator.setData("Width", Style.controlHeightM + Style.marginM, actionsIndex)
		table.widthDecorator.setData("WidthPercent", -1, actionsIndex)
		table.setWidth()
	}

	property var menuRow: null

	function showShareActions(row, incoming, menuX, menuY){
		sharesPage.menuRow = row
		shareActionsModel.clear()
		if (!incoming){
			shareActionsModel.append({"id": "Terms", "name": qsTr("Change access..."), "icon": "", "isEnabled": true})
			shareActionsModel.append({"id": "Revoke", "name": qsTr("Revoke"), "icon": "", "isEnabled": true})
		}
		else if (row.status === "Active"){
			shareActionsModel.append({"id": "Distribution", "name": qsTr("Who sees it..."), "icon": "", "isEnabled": true})
			shareActionsModel.append({"id": "Decline", "name": qsTr("Decline"), "icon": "", "isEnabled": true})
		}
		else {
			shareActionsModel.append({"id": "Accept", "name": qsTr("Accept"), "icon": "", "isEnabled": true})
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
			sharesPage.openTermsDialog([row.id], row.accessLevel)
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

	CustomScrollbar {
		id: scrollbar

		z: parent.z + 1
		anchors.right: parent.right
		anchors.top: flickable.top
		anchors.bottom: flickable.bottom
		secondSize: Style.marginM
		targetItem: flickable
	}

	Flickable {
		id: flickable

		anchors.fill: parent
		anchors.topMargin: Style.marginXL
		contentHeight: bodyColumn.height + Style.marginXL
		boundsBehavior: Flickable.StopAtBounds
		clip: true

		Column {
			id: bodyColumn

			anchors.horizontalCenter: parent.horizontalCenter
			width: Math.min(flickable.width - 2 * Style.marginXL, Style.contentWidthMax)
			spacing: Style.marginM

			BaseText {
				width: parent.width
				visible: sharesPage.errorText !== ""
				text: sharesPage.errorText
				color: Style.errorTextColor
				wrapMode: Text.WordWrap
			}

			GroupHeaderView {
				width: parent.width
				title: qsTr("Received")
			}

			BaseText {
				width: parent.width
				text: qsTr("Documents shared with this organization under its contracts are visible to its members within their own permissions, as far as the organization gives them: to every member, to some groups, or to the members distributing the received documents only.")
				color: Style.inactiveTextColor
				font.pixelSize: Style.fontSizeS
				wrapMode: Text.WordWrap
			}

			Item {
				width: parent.width
				height: Style.controlHeightM
				visible: sharesPage.contractId !== ""

				BaseText {
					anchors.left: parent.left
					anchors.right: contractDistributionButton.left
					anchors.rightMargin: Style.marginM
					anchors.verticalCenter: parent.verticalCenter
					text: qsTr("Documents received under this contract are seen by: %1").arg(sharesPage.distributionText(sharesPage.contractDistributionMode, sharesPage.contractGroupIds.length))
					elide: Text.ElideRight
				}

				Button {
					id: contractDistributionButton
					anchors.right: parent.right
					anchors.verticalCenter: parent.verticalCenter
					text: qsTr("Change...")
					onClicked: {
						ModalDialogManager.openDialog(distributionDialogComp, {"shareIds": [], "isForContract": true, "mode": sharesPage.contractDistributionMode, "groupIds": sharesPage.contractGroupIds})
					}
				}
			}

			Row {
				spacing: Style.marginS
				visible: sharesPage.checkedIncomingIds.length > 0

				BaseText {
					anchors.verticalCenter: parent.verticalCenter
					text: qsTr("Checked: %1").arg(sharesPage.checkedIncomingIds.length)
				}

				Button {
					text: qsTr("Who sees them...")
					onClicked: {
						sharesPage.openDistributionDialog(sharesPage.checkedIncomingIds, "ContractDefault", [])
					}
				}

				Button {
					text: qsTr("Decline")
					onClicked: {
						sharesPage.setStatus(sharesPage.checkedIncomingIds, "Declined")
					}
				}

				Button {
					text: qsTr("Accept")
					onClicked: {
						sharesPage.setStatus(sharesPage.checkedIncomingIds, "Active")
					}
				}
			}

			BaseText {
				visible: sharesPage.incomingShares.length === 0
				text: qsTr("No documents are shared with this organization")
				color: Style.inactiveTextColor
			}

			Table {
				id: incomingTable
				visible: sharesPage.incomingShares.length > 0
				width: parent.width
				height: incomingTable.contentHeight + incomingTable.headerHeight
				selectable: false
				checkable: true
				elements: sharesPage.incomingShares

				onCheckedItemsChanged: {
					sharesPage.checkedIncomingIds = sharesPage.checkedIds(incomingTable, sharesPage.incomingShares)
				}
			}

			Item {
				width: parent.width
				height: Style.marginS
			}

			GroupHeaderView {
				width: parent.width
				title: qsTr("Shared by us")
			}

			BaseText {
				visible: sharesPage.outgoingShares.length === 0
				text: qsTr("This organization shares no documents")
				color: Style.inactiveTextColor
			}

			Row {
				spacing: Style.marginS
				visible: sharesPage.checkedOutgoingIds.length > 0

				BaseText {
					anchors.verticalCenter: parent.verticalCenter
					text: qsTr("Checked: %1").arg(sharesPage.checkedOutgoingIds.length)
				}

				Button {
					text: qsTr("Change access...")
					onClicked: {
						sharesPage.openTermsDialog(sharesPage.checkedOutgoingIds, "View")
					}
				}

				Button {
					text: qsTr("Revoke")
					onClicked: {
						sharesPage.confirmRemoveShares(sharesPage.checkedOutgoingIds)
					}
				}
			}

			Table {
				id: outgoingTable
				visible: sharesPage.outgoingShares.length > 0
				width: parent.width
				height: outgoingTable.contentHeight + outgoingTable.headerHeight
				selectable: false
				checkable: true
				elements: sharesPage.outgoingShares

				onCheckedItemsChanged: {
					sharesPage.checkedOutgoingIds = sharesPage.checkedIds(outgoingTable, sharesPage.outgoingShares)
				}
			}
		}
	}

	TableHeaders {
		id: incomingHeaders

		Component.onCompleted: {
			addHeader("objectName", qsTr("Document"), false, false)
			addHeader("ownerTenantName", qsTr("From"), false, false)
			addHeader("contractName", qsTr("Contract"), false, false)
			addHeader("access", qsTr("Access"), false, false)
			addHeader("distribution", qsTr("Seen by"), false, false)
			addHeader("state", qsTr("State"), false, false)
			addHeader("actions", "", false, false)
			incomingTable.headers = incomingHeaders
			incomingTable.setColumnContentById("objectName", incomingDocumentCellComp)
			incomingTable.setColumnContentById("actions", incomingActionsCellComp)
			sharesPage.setColumnWidths(incomingTable, incomingHeaders)
		}
	}

	TableHeaders {
		id: outgoingHeaders

		Component.onCompleted: {
			addHeader("objectName", qsTr("Document"), false, false)
			addHeader("targetTenantName", qsTr("To"), false, false)
			addHeader("contractName", qsTr("Contract"), false, false)
			addHeader("access", qsTr("Access"), false, false)
			addHeader("state", qsTr("State"), false, false)
			addHeader("actions", "", false, false)
			outgoingTable.headers = outgoingHeaders
			outgoingTable.setColumnContentById("objectName", outgoingDocumentCellComp)
			outgoingTable.setColumnContentById("actions", outgoingActionsCellComp)
			sharesPage.setColumnWidths(outgoingTable, outgoingHeaders)
		}
	}

	Component {
		id: incomingDocumentCellComp

		TableCellDelegateBase {
			id: incomingDocumentCell
			readonly property var rowData: incomingDocumentCell.getRowData()
			readonly property bool canOpen: incomingDocumentCell.rowData ? incomingDocumentCell.rowData.status === "Active" : false

			BaseText {
				anchors.verticalCenter: parent.verticalCenter
				anchors.left: parent.left
				anchors.leftMargin: Style.marginM
				width: Math.min(implicitWidth, parent.width - 2 * Style.marginM)
				text: incomingDocumentCell.rowData ? incomingDocumentCell.rowData.objectName : ""
				font.underline: incomingLinkArea.containsMouse && incomingDocumentCell.canOpen
				color: incomingDocumentCell.canOpen ? Style.linkColor : Style.textColor
				elide: Text.ElideRight

				MouseArea {
					id: incomingLinkArea
					anchors.fill: parent
					hoverEnabled: true
					enabled: incomingDocumentCell.canOpen
					cursorShape: Qt.PointingHandCursor
					onClicked: {
						sharesPage.openDocument(incomingDocumentCell.rowData, incomingDocumentCell.rowData.accessLevel !== "Edit")
					}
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

				MouseArea {
					id: outgoingLinkArea
					anchors.fill: parent
					hoverEnabled: true
					cursorShape: Qt.PointingHandCursor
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

			property var shareIds: []
			property string accessLevel: "View"
			property int expirationDays: 0
			property string message: ""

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

				sharesPage.updateShares(termsDialog.shareIds, termsDialog.accessLevel, validUntil, termsDialog.message.trim())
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
								checked: termsDialog.accessLevel !== "Edit"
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

							width: parent.width
							height: Style.controlHeightM
							placeHolderText: qsTr("Optional note for the organizations")

							onTextEdited: {
								termsDialog.message = termsMessageInput.text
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

	ContractTenantInput {
		id: getContractsInput
	}

	// The numbers and the names of the contracts, for the column of the contract
	GqlSdlRequestSender {
		id: getContractsSender

		gqlCommandId: ImtauthContractsSdlCommandIds.s_getContracts

		function onResult(data){
			let names = {}
			let contracts = data && data.contracts ? data.contracts : []
			for (let i = 0; i < contracts.length; i++){
				let number = contracts[i].number ? String(contracts[i].number) : ""
				let name = contracts[i].name ? String(contracts[i].name) : ""
				names[String(contracts[i].id)] = number !== "" ? number + " " + name : name
			}

			sharesPage.contractNames = names
			sharesPage.updateModel()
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

	GetOrganizationDocumentSharesInput {
		id: getIncomingInput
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

	GqlSdlRequestSender {
		id: getIncomingSender

		gqlCommandId: ImtbaseDocumentSharesSdlCommandIds.s_getOrganizationDocumentShares

		sdlObjectComp: Component {
			GetOrganizationDocumentSharesPayload {
				onFinished: {
					sharesPage.incomingShares = sharesPage.createShareRows(m_shares)
				}
			}
		}

		function onError(message, type){
			sharesPage.errorText = message
		}
	}

	GetOrganizationDocumentSharesInput {
		id: getOutgoingInput
	}

	GqlSdlRequestSender {
		id: getOutgoingSender

		gqlCommandId: ImtbaseDocumentSharesSdlCommandIds.s_getOrganizationDocumentShares

		sdlObjectComp: Component {
			GetOrganizationDocumentSharesPayload {
				onFinished: {
					sharesPage.outgoingShares = sharesPage.createShareRows(m_shares)
				}
			}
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
	}
}
