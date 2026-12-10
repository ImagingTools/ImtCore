// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0
import imtgui 1.0
import imtguigql 1.0
import imtauthgui 1.0
import imtauthProfileSdl 1.0
import imtbaseImtCollectionSdl 1.0

/**
 * TransferDocumentsDialog
 *
 * Moves the selected documents of a collection to another space of the user: one of its organizations or the personal space.
 * The documents keep their IDs. A chosen space is checked at once by a dry run of TransferDocuments,
 * which tells for each document whether it moves and how many of its shares are revoked.
 * The transfer itself is sent by the caller through the transferRequested signal.
 */
Dialog {
	id: transferDialog

	width: Math.min(ModalDialogManager.activeView.width - 2 * Style.marginXL, Style.sizeHintXL)
	backgroundColor: Style.baseColor
	title: transferDialog.objectIds.length === 1 && transferDialog.documentName !== ""
		? qsTr("Move \"%1\"").arg(transferDialog.documentName)
		: qsTr("Move %1 documents").arg(transferDialog.objectIds.length)

	property string collectionId: ""
	property var objectIds: []
	property string documentName: ""
	property var permissionPaths: ({})

	// The spaces the documents can go to: [{id, name, tenantType, detail}]
	property var targets: []
	property bool isLoading: true
	property string selectedTargetId: ""
	property string selectedTargetType: ""
	property string errorText: ""

	// The result of the dry run for the selected space
	property bool isChecking: false
	property int readyCount: 0
	property int sharesCount: 0
	// The documents that stay: [{name, reason}]
	property var skippedItems: []

	signal transferRequested(string targetTenantId, string targetTenantType)

	Component.onCompleted: {
		addButton(Enums.ok, qsTr("Move"), false)
		addButton(Enums.cancel, qsTr("Cancel"), true)
	}

	onStarted: {
		transferDialog.setButtonEnabled(Enums.ok, false)
		transferDialog.loadTargets()
	}

	onFinished: {
		if (buttonId != Enums.ok || transferDialog.selectedTargetId === "" || transferDialog.readyCount === 0){
			return
		}

		transferDialog.transferRequested(transferDialog.selectedTargetId, transferDialog.selectedTargetType)
	}

	Keys.onPressed: {
		if (event.key === Qt.Key_Escape){
			transferDialog.finished(Enums.cancel)
		}
	}

	function loadTargets(){
		transferDialog.isLoading = true
		organizationsInput.m_id = AuthorizationController.userTokenProvider.userId
		organizationsInput.m_productId = AuthorizationController.productId
		organizationsSender.send(organizationsInput)
	}

	// The personal space and the own organizations, without the current space; a delegated access gives no space of the user
	function readTargets(data){
		let currentTenantId = AuthorizationController.currentTenantId || ""
		let targets = []
		if (currentTenantId !== ""){
			targets.push({"id": AuthorizationController.userTokenProvider.userId, "name": qsTr("Personal space"), "tenantType": "User", "detail": ""})
		}

		let organizations = data && data.organizations ? data.organizations : []
		for (let i = 0; i < organizations.length; i++){
			let organization = organizations[i]
			let id = organization.id ? String(organization.id) : ""
			if (id === "" || id === currentTenantId || !organization.isActive || organization.isDelegated){
				continue
			}

			targets.push({"id": id, "name": organization.name ? String(organization.name) : id, "tenantType": "Organization", "detail": organization.role ? String(organization.role) : ""})
		}

		return targets
	}

	function selectTarget(target){
		transferDialog.selectedTargetId = target.id
		transferDialog.selectedTargetType = target.tenantType
		transferDialog.setResult(0, 0, [])
		transferDialog.isChecking = true

		dryRunInput.m_collectionId = transferDialog.collectionId
		dryRunInput.m_objectIds = transferDialog.objectIds
		dryRunInput.m_targetTenantId = target.id
		dryRunInput.m_targetTenantType = target.tenantType
		dryRunInput.m_dryRun = true
		dryRunSender.send(dryRunInput)
	}

	function setResult(readyCount, sharesCount, skippedItems){
		transferDialog.readyCount = readyCount
		transferDialog.sharesCount = sharesCount
		transferDialog.skippedItems = skippedItems
		transferDialog.setButtonEnabled(Enums.ok, readyCount > 0)
		transferDialog.setButtonName(Enums.ok, readyCount > 0 ? qsTr("Move (%1)").arg(readyCount) : qsTr("Move"))
	}

	function readResult(data){
		let readyCount = 0
		let sharesCount = 0
		let skippedItems = []
		let items = data && data.items ? data.items : []
		for (let i = 0; i < items.length; i++){
			let item = items[i]
			if (String(item.status) === "Ready"){
				readyCount++
				sharesCount += item.sharesCount ? Number(item.sharesCount) : 0
			}
			else{
				skippedItems.push({"name": item.name ? String(item.name) : String(item.objectId), "reason": item.reason ? String(item.reason) : ""})
			}
		}

		transferDialog.setResult(readyCount, sharesCount, skippedItems)
	}

	contentComp: Component {
		Item {
			width: transferDialog.width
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
					visible: transferDialog.errorText !== ""
					text: transferDialog.errorText
					color: Style.errorTextColor
					wrapMode: Text.WordWrap
				}

				// No other space: one message instead of an empty list
				Rectangle {
					width: parent.width
					height: emptyText.height + 2 * Style.marginL
					visible: transferDialog.targets.length === 0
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
						text: transferDialog.isLoading
							? qsTr("Loading...")
							: qsTr("There is no other space to move the documents to. Documents move between your organizations and your personal space.")
					}
				}

				Column {
					width: parent.width
					spacing: Style.marginXS
					visible: transferDialog.targets.length > 0

					BaseText {
						text: qsTr("Move to")
						font.bold: true
					}

					BaseText {
						width: parent.width
						text: qsTr("Only the documents you created can be moved. They keep their IDs and leave this space.")
						color: Style.inactiveTextColor
						font.pixelSize: Style.fontSizeS
						wrapMode: Text.WordWrap
					}

					Rectangle {
						width: parent.width
						height: Math.min(targetsList.contentHeight, 6 * Style.controlHeightL) + 2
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
							model: transferDialog.targets

							delegate: Rectangle {
								id: targetRow

								readonly property bool selected: modelData.id === transferDialog.selectedTargetId

								width: targetsList.width
								height: Style.controlHeightL
								color: targetRow.selected ? Style.selectedColor : (targetRowMouseArea.containsMouse ? Style.hover : "transparent")

								MouseArea {
									id: targetRowMouseArea

									anchors.fill: parent
									hoverEnabled: true
									cursorShape: Qt.PointingHandCursor

									onClicked: {
										transferDialog.selectTarget(modelData)
									}
								}

								Image {
									id: targetIcon

									anchors.left: parent.left
									anchors.leftMargin: Style.marginM
									anchors.verticalCenter: parent.verticalCenter
									width: Style.iconSizeS
									height: width
									sourceSize.width: width
									sourceSize.height: height
									source: "qrc:/" + Style.getIconPath(modelData.tenantType === "User" ? "Icons/Account" : "Icons/Organization", Icon.State.On, Icon.Mode.Normal)
								}

								BaseText {
									anchors.left: targetIcon.right
									anchors.leftMargin: Style.marginM
									anchors.right: detailText.left
									anchors.rightMargin: Style.marginM
									anchors.verticalCenter: parent.verticalCenter
									text: modelData.name
									font.bold: targetRow.selected
									elide: Text.ElideRight
								}

								BaseText {
									id: detailText

									anchors.right: parent.right
									anchors.rightMargin: Style.marginM
									anchors.verticalCenter: parent.verticalCenter
									text: modelData.detail
									color: Style.inactiveTextColor
									font.pixelSize: Style.fontSizeS
								}

								Rectangle {
									anchors.left: parent.left
									anchors.right: parent.right
									anchors.bottom: parent.bottom
									height: 1
									color: Style.borderColor
									visible: index < transferDialog.targets.length - 1
								}
							}
						}
					}
				}

				// What the transfer does with the documents in the chosen space
				Column {
					width: parent.width
					spacing: Style.marginS
					visible: transferDialog.selectedTargetId !== ""

					BaseText {
						width: parent.width
						text: transferDialog.isChecking
							? qsTr("Checking the documents...")
							: qsTr("%1 of %2 documents will be moved").arg(transferDialog.readyCount).arg(transferDialog.objectIds.length)
						font.bold: true
						wrapMode: Text.WordWrap
					}

					BaseText {
						width: parent.width
						visible: !transferDialog.isChecking && transferDialog.sharesCount > 0
						text: qsTr("%1 shares of the documents will be revoked: the organizations they are shared with lose access.").arg(transferDialog.sharesCount)
						color: Style.errorTextColor
						wrapMode: Text.WordWrap
					}

					BaseText {
						width: parent.width
						visible: !transferDialog.isChecking && transferDialog.readyCount > 0
						text: qsTr("Links of other documents to the moved ones show as unavailable until those documents are moved as well. Tags and groups of this space are not available in the new one.")
						color: Style.inactiveTextColor
						font.pixelSize: Style.fontSizeS
						wrapMode: Text.WordWrap
					}

					// The documents that stay, with the reason
					Repeater {
						model: transferDialog.isChecking ? [] : transferDialog.skippedItems

						delegate: BaseText {
							width: bodyColumn.width
							text: modelData.reason !== "" ? qsTr("%1: %2").arg(modelData.name).arg(modelData.reason) : modelData.name
							color: Style.inactiveTextColor
							font.pixelSize: Style.fontSizeS
							elide: Text.ElideRight
						}
					}
				}
			}
		}
	}

	GetProfileInput {
		id: organizationsInput
	}

	GqlSdlRequestSender {
		id: organizationsSender

		gqlCommandId: ImtauthProfileSdlCommandIds.s_getUserOrganizations

		function onResult(data){
			transferDialog.isLoading = false
			transferDialog.targets = transferDialog.readTargets(data)
		}

		function onError(message, type){
			transferDialog.isLoading = false
			transferDialog.targets = transferDialog.readTargets(null)
			transferDialog.errorText = message
		}
	}

	TransferDocumentsInput {
		id: dryRunInput
	}

	GqlSdlRequestSender {
		id: dryRunSender

		gqlCommandId: ImtbaseImtCollectionSdlCommandIds.s_transferDocuments
		permissionPath: transferDialog.permissionPaths[gqlCommandId] || ""
		requestType: 1

		function onResult(data){
			transferDialog.isChecking = false
			if (!data || (data.errorMessage && data.errorMessage !== "")){
				transferDialog.errorText = data && data.errorMessage ? data.errorMessage : qsTr("The documents could not be checked")
				transferDialog.setResult(0, 0, [])
				return
			}

			transferDialog.errorText = ""
			transferDialog.readResult(data)
		}

		function onError(message, type){
			transferDialog.isChecking = false
			transferDialog.errorText = message
			transferDialog.setResult(0, 0, [])
		}
	}
}
