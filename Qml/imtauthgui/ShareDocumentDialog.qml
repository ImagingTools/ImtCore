// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0
import imtgui 1.0
import imtguigql 1.0
import imtauthgui 1.0
import imtbaseImtCollectionSdl 1.0

/**
 * ShareDocumentDialog
 *
 * Shares the selected documents of a collection, one or many, with the parties of the contracts in force allowing it.
 * One request (GetDocumentShareTargets) gives the contracts, the organizations each one allows to share with,
 * and how the documents are shared with them already. The organizations are checked under each contract:
 * the documents go under several contracts at once, also to the same organization.
 * For a single document an organization shows the access it has under the contract, which can be removed in place.
 * The share request itself is sent by the caller through the shareRequested signal: all the shares or none.
 */
Dialog {
	id: shareDialog

	width: Math.min(ModalDialogManager.activeView.width - 2 * Style.marginXL, Style.sizeHintXL)
	backgroundColor: Style.baseColor
	title: shareDialog.objectIds.length === 1 && shareDialog.documentName !== ""
		? qsTr("Share \"%1\"").arg(shareDialog.documentName)
		: qsTr("Share %1 documents").arg(shareDialog.objectIds.length)

	property string collectionId: ""
	property var objectIds: []
	property string documentName: ""
	property var permissionPaths: ({})

	// The rows of the list: a contract, then the organizations it allows to share with
	// [{key, isContract, contractId, title}] or [{key, isContract: false, contractId, tenantId, name, sharedCount, shareId, accessLevel}]
	property var rows: []
	property int targetsCount: 0
	property bool isLoading: true
	// The checked organizations, as "tenantId/contractId"
	property var selectedKeys: []
	property string errorText: ""
	property string accessLevel: "View"
	property int expirationDays: 0
	property string message: ""

	readonly property bool canShare: shareDialog.targetsCount > 0

	// targetContractIds: the contract of each organization of targetTenantIds, in its order
	signal shareRequested(var targetTenantIds, var targetContractIds, string accessLevel, string validUntil, string message)

	Component.onCompleted: {
		addButton(Enums.ok, qsTr("Share"), false, false, "primary")
		addButton(Enums.cancel, qsTr("Cancel"), true)
	}

	onStarted: {
		shareDialog.setButtonEnabled(Enums.ok, false)
		shareDialog.loadTargets()
	}

	onFinished: {
		if (buttonId != Enums.ok || shareDialog.selectedKeys.length === 0){
			return
		}

		let tenantIds = []
		let contractIds = []
		for (let i = 0; i < shareDialog.rows.length; i++){
			let row = shareDialog.rows[i]
			if (!row.isContract && shareDialog.selectedKeys.indexOf(row.key) >= 0){
				tenantIds.push(row.tenantId)
				contractIds.push(row.contractId)
			}
		}

		shareDialog.shareRequested(tenantIds, contractIds, shareDialog.accessLevel, shareDialog.computeValidUntil(), shareDialog.message.trim())
	}

	Keys.onPressed: {
		if (event.key === Qt.Key_Escape){
			shareDialog.finished(Enums.cancel)
		}
	}

	function loadTargets(){
		shareDialog.isLoading = true
		getTargetsInput.m_collectionId = shareDialog.collectionId
		getTargetsInput.m_objectIds = shareDialog.objectIds
		getTargetsSender.send(getTargetsInput)
	}

	function readRows(data){
		let rows = []
		let targetsCount = 0
		let contracts = data && data.contracts ? data.contracts : []
		for (let i = 0; i < contracts.length; i++){
			let contractId = String(contracts[i].contractId)
			let number = contracts[i].number ? String(contracts[i].number) : ""
			let name = contracts[i].name ? String(contracts[i].name) : ""
			rows.push({"key": contractId, "isContract": true, "contractId": contractId, "title": number !== "" ? number + " " + name : name})

			let targets = contracts[i].targets ? contracts[i].targets : []
			for (let j = 0; j < targets.length; j++){
				let tenantId = String(targets[j].tenantId)
				rows.push({
					"key": tenantId + "/" + contractId,
					"isContract": false,
					"contractId": contractId,
					"tenantId": tenantId,
					"name": targets[j].tenantName ? String(targets[j].tenantName) : tenantId,
					"sharedCount": targets[j].sharedCount ? Number(targets[j].sharedCount) : 0,
					"shareId": targets[j].shareId ? String(targets[j].shareId) : "",
					"accessLevel": targets[j].accessLevel ? String(targets[j].accessLevel) : ""
				})
				targetsCount++
			}
		}

		shareDialog.targetsCount = targetsCount

		return rows
	}

	// The checked organizations still offered stay checked when the list is read again
	function setRows(rows){
		let selectedKeys = []
		for (let i = 0; i < rows.length; i++){
			if (!rows[i].isContract && shareDialog.selectedKeys.indexOf(rows[i].key) >= 0){
				selectedKeys.push(rows[i].key)
			}
		}

		shareDialog.rows = rows
		shareDialog.setSelectedKeys(selectedKeys)
	}

	function setSelectedKeys(keys){
		shareDialog.selectedKeys = keys
		shareDialog.setButtonEnabled(Enums.ok, keys.length > 0)
	}

	function toggleTarget(key){
		let keys = shareDialog.selectedKeys.slice()
		let index = keys.indexOf(key)
		if (index >= 0){
			keys.splice(index, 1)
		}
		else{
			keys.push(key)
		}

		shareDialog.setSelectedKeys(keys)
	}

	// Checks every organization of the contract, or clears them when all are checked
	function toggleContract(contractId){
		let contractKeys = []
		let checkedCount = 0
		for (let i = 0; i < shareDialog.rows.length; i++){
			let row = shareDialog.rows[i]
			if (!row.isContract && row.contractId === contractId){
				contractKeys.push(row.key)
				if (shareDialog.selectedKeys.indexOf(row.key) >= 0){
					checkedCount++
				}
			}
		}

		let keys = []
		for (let i = 0; i < shareDialog.selectedKeys.length; i++){
			if (contractKeys.indexOf(shareDialog.selectedKeys[i]) < 0){
				keys.push(shareDialog.selectedKeys[i])
			}
		}

		if (checkedCount < contractKeys.length){
			keys = keys.concat(contractKeys)
		}

		shareDialog.setSelectedKeys(keys)
	}

	function contractCheckState(contractId, selectedKeys){
		let count = 0
		let checkedCount = 0
		for (let i = 0; i < shareDialog.rows.length; i++){
			let row = shareDialog.rows[i]
			if (!row.isContract && row.contractId === contractId){
				count++
				if (selectedKeys.indexOf(row.key) >= 0){
					checkedCount++
				}
			}
		}

		return checkedCount === 0 ? Qt.Unchecked : (checkedCount === count ? Qt.Checked : Qt.PartiallyChecked)
	}

	// Taking the access away acts at once on the organization: it is asked first, as on the page of the shared documents
	function confirmRevokeShare(shareId, organizationName){
		ModalDialogManager.showConfirmationDialog(qsTr("Remove access"),
			qsTr("\"%1\" loses the access to the documents at once. To give it back, the documents have to be shared again.").arg(organizationName || ""),
			function(result){
				if (result === Enums.yes){
					shareDialog.revokeShare(shareId)
				}
			}, false, true)
	}

	function revokeShare(shareId){
		revokeSharesInput.m_collectionId = shareDialog.collectionId
		revokeSharesInput.m_shareIds = [shareId]
		revokeSharesSender.send(revokeSharesInput)
	}

	// What the organization has of the documents under the contract already
	function targetStateText(row){
		if (row.shareId !== ""){
			return row.accessLevel === "Edit" ? qsTr("Can edit") : qsTr("Can view")
		}

		if (row.sharedCount > 0){
			return qsTr("Has %1 of %2").arg(row.sharedCount).arg(shareDialog.objectIds.length)
		}

		return ""
	}

	function computeValidUntil(){
		if (shareDialog.expirationDays <= 0){
			return ""
		}

		let date = new Date()
		date.setDate(date.getDate() + shareDialog.expirationDays)

		return date.toISOString()
	}

	contentComp: Component {
		Item {
			width: shareDialog.width
			height: bodyColumn.height + 2 * Style.marginXL

			Column {
				id: bodyColumn

				anchors.top: parent.top
				anchors.topMargin: Style.marginXL
				anchors.left: parent.left
				anchors.leftMargin: Style.marginXL
				anchors.right: parent.right
				anchors.rightMargin: Style.marginXL

				spacing: Style.marginL

				BaseText {
					width: parent.width
					visible: shareDialog.errorText !== ""
					text: shareDialog.errorText
					color: Style.errorTextColor
					wrapMode: Text.WordWrap
				}

				// Nothing to share under: one message instead of an empty form
				Rectangle {
					width: parent.width
					height: emptyText.height + 2 * Style.marginL
					visible: !shareDialog.canShare
					radius: Style.radiusM
					color: Style.alternateBaseColor
					border.width: 1
					border.color: Style.borderColor

					BaseText {
						id: emptyText
						anchors.left: parent.left
						anchors.right: parent.right
						anchors.verticalCenter: parent.verticalCenter
						anchors.margins: Style.marginL
						horizontalAlignment: Text.AlignHCenter
						wrapMode: Text.WordWrap
						color: Style.inactiveTextColor
						text: shareDialog.isLoading
							? qsTr("Loading...")
							: qsTr("There is nobody to share with. Documents are shared with the parties of a contract in force whose links allow to share documents.")
					}
				}

				// The contracts and their organizations
				Column {
					width: parent.width
					spacing: Style.marginXS
					visible: shareDialog.canShare

					BaseText {
						text: shareDialog.selectedKeys.length > 0
							? qsTr("Share with (%1 selected)").arg(shareDialog.selectedKeys.length)
							: qsTr("Share with")
						font.bold: true
					}

					BaseText {
						width: parent.width
						text: qsTr("Check the organizations under each contract the documents go under. An organization may get them under several contracts.")
						color: Style.inactiveTextColor
						font.pixelSize: Style.fontSizeS
						wrapMode: Text.WordWrap
					}

					Rectangle {
						width: parent.width
						height: Math.min(targetsList.contentHeight, 8 * Style.controlHeightL) + 2
						radius: Style.radiusM
						color: Style.baseColor
						border.width: 1
						border.color: Style.borderColor
						clip: true

						ListView {
							id: targetsList

							anchors.fill: parent
							anchors.margins: 1
							clip: true
							boundsBehavior: Flickable.StopAtBounds
							model: shareDialog.rows

							delegate: Rectangle {
								id: targetRow

								readonly property bool selected: !modelData.isContract && shareDialog.selectedKeys.indexOf(modelData.key) >= 0
								readonly property string stateText: modelData.isContract ? "" : shareDialog.targetStateText(modelData)

								width: targetsList.width
								height: modelData.isContract ? Style.controlHeightM : Style.controlHeightL
								color: modelData.isContract ? Style.alternateBaseColor
									: (targetRow.selected ? Style.selectedColor : (targetRowMouseArea.containsMouse ? Style.hover : "transparent"))

								MouseArea {
									id: targetRowMouseArea

									anchors.fill: parent
									hoverEnabled: true
									cursorShape: Qt.PointingHandCursor

									onClicked: {
										if (modelData.isContract){
											shareDialog.toggleContract(modelData.contractId)
										}
										else{
											shareDialog.toggleTarget(modelData.key)
										}
									}
								}

								CheckBox {
									id: targetCheckBox

									anchors.left: parent.left
									anchors.leftMargin: modelData.isContract ? Style.marginM : Style.marginM + Style.marginL
									anchors.verticalCenter: parent.verticalCenter
									isActive: false
									checkState: modelData.isContract
										? shareDialog.contractCheckState(modelData.contractId, shareDialog.selectedKeys)
										: (targetRow.selected ? Qt.Checked : Qt.Unchecked)
								}

								BaseText {
									anchors.left: targetCheckBox.right
									anchors.leftMargin: Style.marginM
									anchors.right: stateRow.left
									anchors.rightMargin: Style.marginM
									anchors.verticalCenter: parent.verticalCenter
									text: modelData.isContract ? qsTr("Contract %1").arg(modelData.title) : modelData.name
									font.bold: modelData.isContract
									elide: Text.ElideRight
								}

								Row {
									id: stateRow

									anchors.right: parent.right
									anchors.rightMargin: Style.marginM
									anchors.verticalCenter: parent.verticalCenter
									spacing: Style.marginM

									// What the organization has already, as a chip
									Rectangle {
										anchors.verticalCenter: parent.verticalCenter
										visible: targetRow.stateText !== ""
										width: stateChipText.width + 2 * Style.marginS
										height: Style.controlHeightS
										radius: height / 2
										color: Style.alternateBaseColor
										border.width: 1
										border.color: Style.borderColor

										BaseText {
											id: stateChipText
											anchors.centerIn: parent
											text: targetRow.stateText
											font.pixelSize: Style.fontSizeS
											color: Style.inactiveTextColor
										}
									}

									BaseText {
										anchors.verticalCenter: parent.verticalCenter
										visible: !modelData.isContract && modelData.shareId !== ""
										text: qsTr("Remove access")
										color: Style.errorColor
										font.pixelSize: Style.fontSizeS

										MouseArea {
											anchors.fill: parent
											cursorShape: Qt.PointingHandCursor

											onClicked: {
												shareDialog.confirmRevokeShare(modelData.shareId, modelData.name)
											}
										}
									}
								}

								Rectangle {
									anchors.left: parent.left
									anchors.right: parent.right
									anchors.bottom: parent.bottom
									height: 1
									color: Style.borderColor
									visible: index < shareDialog.rows.length - 1
								}
							}
						}
					}
				}

				// The terms of the shares
				GroupElementView {
					width: parent.width
					visible: shareDialog.canShare

					ElementView {
						name: qsTr("Access")
						description: shareDialog.accessLevel === "Edit"
							? qsTr("The organizations can open and change the documents. Only yours can delete them.")
							: qsTr("The organizations can open the documents, but cannot change them.")
						controlComp: Component {
							SegmentedButton {
								height: Style.controlHeightM
								isExclusive: true

								Button {
									checkable: true
									checked: true
									text: qsTr("Can view")
									widthFromDecorator: true
									heightFromDecorator: true
								}

								Button {
									checkable: true
									text: qsTr("Can edit")
									widthFromDecorator: true
									heightFromDecorator: true
								}

								onClicked: {
									shareDialog.accessLevel = index === 1 ? "Edit" : "View"
								}
							}
						}
					}

					ElementView {
						name: qsTr("Expires")
						controlComp: Component {
							ComboBox {
								id: expirationCb

								width: Style.sizeHintXXS
								height: Style.controlHeightM
								model: expirationModel
								currentIndex: 0

								onCurrentIndexChanged: {
									shareDialog.expirationDays = Number(expirationModel.getData("id", expirationCb.currentIndex))
								}
							}
						}
					}

					TextInputElementView {
						id: messageInput
						name: qsTr("Message")
						placeHolderText: qsTr("Optional note for the organizations")

						onTextChanged: {
							shareDialog.message = messageInput.text
						}
					}
				}
			}
		}
	}

	TreeItemModel {
		id: expirationModel

		Component.onCompleted: {
			let index = expirationModel.insertNewItem()
			expirationModel.setData("id", "0", index)
			expirationModel.setData("name", qsTr("Never"), index)

			index = expirationModel.insertNewItem()
			expirationModel.setData("id", "7", index)
			expirationModel.setData("name", qsTr("In 7 days"), index)

			index = expirationModel.insertNewItem()
			expirationModel.setData("id", "30", index)
			expirationModel.setData("name", qsTr("In 30 days"), index)

			index = expirationModel.insertNewItem()
			expirationModel.setData("id", "90", index)
			expirationModel.setData("name", qsTr("In 90 days"), index)
		}
	}

	GetDocumentShareTargetsInput {
		id: getTargetsInput
	}

	// The contracts, their organizations and the shares of the documents, in one request
	GqlSdlRequestSender {
		id: getTargetsSender

		gqlCommandId: ImtbaseImtCollectionSdlCommandIds.s_getDocumentShareTargets
		permissionPath: shareDialog.permissionPaths[gqlCommandId] || ""

		function onResult(data){
			shareDialog.isLoading = false
			if (!data || (data.errorMessage && data.errorMessage !== "")){
				shareDialog.errorText = data && data.errorMessage ? data.errorMessage : qsTr("The organizations to share with could not be read")
				shareDialog.targetsCount = 0
				shareDialog.setRows([])
				return
			}

			shareDialog.errorText = ""
			shareDialog.setRows(shareDialog.readRows(data))
		}

		function onError(message, type){
			shareDialog.isLoading = false
			shareDialog.errorText = message
		}
	}

	RevokeDocumentSharesInput {
		id: revokeSharesInput
	}

	GqlSdlRequestSender {
		id: revokeSharesSender

		gqlCommandId: ImtbaseImtCollectionSdlCommandIds.s_revokeDocumentShares
		permissionPath: shareDialog.permissionPaths[gqlCommandId] || ""
		requestType: 1

		sdlObjectComp: Component {
			RevokeDocumentSharesPayload {
				onFinished: {
					shareDialog.loadTargets()
				}
			}
		}
	}
}
