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
 * The documents keep their IDs.
 * Left: the spaces, with a filter. Right: every selected document with what happens to it.
 * A chosen space is checked at once by a dry run of TransferDocuments. The transfer runs in the dialog:
 * if every document moved, the dialog closes; else it stays and shows which documents did not move and why.
 * The dialog keeps its size for any number of documents and spaces: the lists scroll.
 */
Dialog {
	id: transferDialog

	width: Math.min(ModalDialogManager.activeView.width - 2 * Style.marginXL, Style.sizeHintXXXL)
	backgroundColor: Style.baseColor
	// While the documents move nothing closes the dialog: Cancel, Escape and the close button of the title send Enums.cancel
	notClosingButtons: transferDialog.isMoving ? (Enums.ok | Enums.cancel) : Enums.ok
	escapeEnabled: !transferDialog.isMoving
	title: transferDialog.objectIds.length === 1 && transferDialog.documentName !== ""
		? qsTr("Move \"%1\"").arg(transferDialog.documentName)
		: qsTr("Move %1 documents").arg(transferDialog.objectIds.length)

	property string collectionId: ""
	property var objectIds: []
	// The names the list shows for objectIds, in their order
	property var objectNames: []
	property string documentName: ""
	property var permissionPaths: ({})

	// The spaces the documents can go to that match the filter text, as far as they are loaded: [{id, name, tenantType, detail}].
	// A user may be in very many organizations: they are searched on the server and read a portion at a time
	property var targets: []
	property string filterText: ""
	property bool isLoading: true
	property bool isLoadingMore: false
	readonly property int organizationsPageSize: 50
	// The organizations read so far, the ones skipped here included, and all the server has for the text
	property int organizationsRead: 0
	property int organizationsTotalCount: 0
	readonly property bool hasMoreOrganizations: transferDialog.organizationsRead < transferDialog.organizationsTotalCount
	property string selectedTargetId: ""
	property string selectedTargetType: ""
	property string selectedTargetName: ""
	property string errorText: ""

	property bool isChecking: false
	// The space of the dry run on its way; empty when none runs
	property string checkedTargetId: ""
	property bool isMoving: false
	// The transfer ran: the list shows its result
	property bool isMoved: false

	property int readyCount: 0
	property int stayCount: 0
	property int movedCount: 0
	property int sharesCount: 0
	// Every document with what happens to it: [{name, statusText, isProblem}]
	property var documentRows: []

	// The names of objectNames by document ID
	property var objectNameMap: ({})

	readonly property int paneHeight: Math.max(Style.sizeHintXS, Math.min(ModalDialogManager.activeView.height - Style.sizeHintXS, Style.sizeHintL))

	// Documents moved: the list of the view reads itself again
	signal documentsMoved(int movedCount)

	Component.onCompleted: {
		addButton(Enums.ok, qsTr("Move"), false)
		addButton(Enums.cancel, qsTr("Cancel"), true)
	}

	onStarted: {
		transferDialog.setButtonEnabled(Enums.ok, false)
		transferDialog.objectNameMap = transferDialog.createObjectNameMap()
		transferDialog.documentRows = transferDialog.createSelectedRows()
		transferDialog.loadTargets()
	}

	onFinished: {
		if (buttonId == Enums.ok){
			transferDialog.moveDocuments()
		}
	}

	// The first portion of the organizations matching the text; the answer of an earlier text is dropped by the sender
	function loadTargets(){
		transferDialog.isLoading = true
		transferDialog.isLoadingMore = false
		transferDialog.sendOrganizationsRequest(0)
	}

	function loadMoreTargets(){
		if (transferDialog.isLoading || transferDialog.isLoadingMore || !transferDialog.hasMoreOrganizations){
			return
		}

		transferDialog.isLoadingMore = true
		transferDialog.sendOrganizationsRequest(transferDialog.organizationsRead)
	}

	function sendOrganizationsRequest(offset){
		organizationsInput.m_id = AuthorizationController.userTokenProvider.userId
		organizationsInput.m_productId = AuthorizationController.productId
		organizationsInput.m_text = transferDialog.filterText.trim()
		organizationsInput.m_offset = offset
		organizationsInput.m_count = transferDialog.organizationsPageSize
		organizationsSender.send(organizationsInput)
	}

	function filterTargets(text){
		transferDialog.filterText = text
		transferDialog.loadTargets()
	}

	// The personal space is no organization of the server: it is offered first while it matches the text
	function personalTargets(){
		let currentTenantId = AuthorizationController.currentTenantId || ""
		let name = qsTr("Personal space")
		let filter = transferDialog.filterText.trim().toLowerCase()
		if (currentTenantId === "" || (filter !== "" && name.toLowerCase().indexOf(filter) < 0)){
			return []
		}

		return [{"id": AuthorizationController.userTokenProvider.userId, "name": name, "tenantType": "User", "detail": ""}]
	}

	// The own organizations of a portion, without the current space; a delegated access gives no space of the user
	function readTargets(data){
		let currentTenantId = AuthorizationController.currentTenantId || ""
		let targets = []
		let organizations = data && data.organizations ? data.organizations : []
		for (let i = 0; i < organizations.length; i++){
			let organization = organizations[i]
			let id = organization.id ? String(organization.id) : ""
			if (id === "" || id === currentTenantId || !organization.isActive || organization.isDelegated){
				continue
			}

			targets.push({"id": id, "name": organization.name ? String(organization.name) : id, "tenantType": "Organization", "detail": transferDialog.getRoleName(organization.role ? String(organization.role) : "")})
		}

		return targets
	}

	// A portion read: the first one starts the list again, the next ones are added to it
	function takeOrganizations(data){
		let organizations = data && data.organizations ? data.organizations : []
		let isFirst = !transferDialog.isLoadingMore
		transferDialog.organizationsRead = (isFirst ? 0 : transferDialog.organizationsRead) + organizations.length
		transferDialog.organizationsTotalCount = data && data.totalCount ? data.totalCount : transferDialog.organizationsRead
		transferDialog.targets = (isFirst ? transferDialog.personalTargets() : transferDialog.targets).concat(transferDialog.readTargets(data))
		transferDialog.isLoading = false
		transferDialog.isLoadingMore = false
	}

	function selectTarget(target){
		if (transferDialog.isMoving || transferDialog.isMoved){
			return
		}

		transferDialog.selectedTargetId = target.id
		transferDialog.selectedTargetType = target.tenantType
		transferDialog.selectedTargetName = target.name
		transferDialog.errorText = ""
		transferDialog.isChecking = true
		transferDialog.setReadyCount(0)

		// One dry run at a time: the running one asks again for the space chosen meanwhile
		if (transferDialog.checkedTargetId === ""){
			transferDialog.checkSelectedTarget()
		}
	}

	function checkSelectedTarget(){
		transferDialog.checkedTargetId = transferDialog.selectedTargetId
		transferDialog.sendTransfer(dryRunSender, true)
	}

	function sendTransfer(sender, isDryRun){
		transferInput.m_collectionId = transferDialog.collectionId
		transferInput.m_objectIds = transferDialog.objectIds
		transferInput.m_targetTenantId = transferDialog.selectedTargetId
		transferInput.m_targetTenantType = transferDialog.selectedTargetType
		transferInput.m_dryRun = isDryRun
		sender.send(transferInput)
	}

	// True if the finished dry run is of the chosen space; else the chosen one is checked now
	function finishCheck(){
		let isCurrent = transferDialog.checkedTargetId === transferDialog.selectedTargetId
		transferDialog.checkedTargetId = ""
		if (!isCurrent){
			transferDialog.checkSelectedTarget()
			return false
		}

		transferDialog.isChecking = false

		return true
	}

	function moveDocuments(){
		if (transferDialog.selectedTargetId === "" || transferDialog.readyCount === 0 || transferDialog.isMoving){
			return
		}

		transferDialog.errorText = ""
		transferDialog.isMoving = true
		transferDialog.setButtonEnabled(Enums.ok, false)
		transferDialog.setButtonEnabled(Enums.cancel, false)
		transferDialog.sendTransfer(moveSender, false)
	}

	function setReadyCount(readyCount){
		transferDialog.readyCount = readyCount
		transferDialog.setButtonEnabled(Enums.ok, readyCount > 0)
		transferDialog.setButtonName(Enums.ok, readyCount > 0 ? qsTr("Move (%1)").arg(readyCount) : qsTr("Move"))
	}

	// The role of the user in the organization, as the organization list shows it
	function getRoleName(role){
		if (role === "Owner"){
			return qsTr("Owner")
		}

		if (role === "Creator"){
			return qsTr("Creator")
		}

		if (role === "Member"){
			return qsTr("Member")
		}

		return role
	}

	function createObjectNameMap(){
		let nameMap = {}
		for (let i = 0; i < transferDialog.objectIds.length && i < transferDialog.objectNames.length; i++){
			nameMap[String(transferDialog.objectIds[i])] = String(transferDialog.objectNames[i])
		}

		return nameMap
	}

	// The name the list shows for the document, else the one of the server
	function getDocumentName(objectId, serverName){
		let name = transferDialog.objectNameMap[String(objectId)]
		if (name){
			return name
		}

		return serverName ? String(serverName) : qsTr("Unnamed document")
	}

	// The selected documents before a space is chosen
	function createSelectedRows(){
		let rows = []
		for (let i = 0; i < transferDialog.objectIds.length; i++){
			rows.push({"name": transferDialog.getDocumentName(transferDialog.objectIds[i], ""), "statusText": "", "isProblem": false})
		}

		return rows
	}

	function getStatusText(item){
		let status = String(item.status)
		if (status === "Ready"){
			let sharesCount = item.sharesCount ? Number(item.sharesCount) : 0
			return sharesCount > 0 ? qsTr("Will be moved, shares revoked: %1").arg(sharesCount) : qsTr("Will be moved")
		}

		if (status === "Done"){
			return qsTr("Moved")
		}

		return item.reason ? String(item.reason) : qsTr("Not moved")
	}

	// The documents that do not move come first
	function readResult(data){
		let problemRows = []
		let otherRows = []
		let readyCount = 0
		let movedCount = 0
		let sharesCount = 0
		let items = data && data.items ? data.items : []
		for (let i = 0; i < items.length; i++){
			let item = items[i]
			let status = String(item.status)
			let isProblem = status !== "Ready" && status !== "Done"
			let row = {"name": transferDialog.getDocumentName(item.objectId, item.name), "statusText": transferDialog.getStatusText(item), "isProblem": isProblem}
			if (isProblem){
				problemRows.push(row)
				continue
			}

			otherRows.push(row)
			if (status === "Ready"){
				readyCount++
				sharesCount += item.sharesCount ? Number(item.sharesCount) : 0
			}
			else{
				movedCount++
			}
		}

		transferDialog.stayCount = problemRows.length
		transferDialog.movedCount = movedCount
		transferDialog.sharesCount = sharesCount
		transferDialog.documentRows = problemRows.concat(otherRows)
		transferDialog.setReadyCount(readyCount)
	}

	function getSummaryText(){
		if (transferDialog.errorText !== ""){
			return transferDialog.errorText
		}

		if (transferDialog.isMoving){
			return qsTr("Moving the documents...")
		}

		if (transferDialog.isMoved){
			return qsTr("Moved to \"%1\": %2. Not moved: %3.").arg(transferDialog.selectedTargetName).arg(transferDialog.movedCount).arg(transferDialog.stayCount)
		}

		if (transferDialog.selectedTargetId === ""){
			return qsTr("Choose where to move the documents.")
		}

		if (transferDialog.isChecking){
			return qsTr("Checking the documents...")
		}

		if (transferDialog.stayCount > 0){
			return qsTr("To \"%1\": %2 will be moved, %3 stay here.").arg(transferDialog.selectedTargetName).arg(transferDialog.readyCount).arg(transferDialog.stayCount)
		}

		return qsTr("To \"%1\": all %2 will be moved.").arg(transferDialog.selectedTargetName).arg(transferDialog.readyCount)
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
					text: AuthorizationController.loggedUserIsSuperuser()
						? qsTr("The documents keep their IDs. Links of other documents to them show as unavailable until those are moved as well. Tags and groups of this space do not move.")
						: qsTr("Only the documents you created can be moved. They keep their IDs. Links of other documents to them show as unavailable until those are moved as well. Tags and groups of this space do not move.")
					color: Style.inactiveTextColor
					font.pixelSize: Style.fontSizeS
					wrapMode: Text.WordWrap
				}

				Row {
					width: parent.width
					height: transferDialog.paneHeight
					spacing: Style.marginXL

					// Where to
					Item {
						id: targetsPane

						width: Math.round((parent.width - Style.marginXL) * 0.4)
						height: parent.height

						BaseText {
							id: targetsTitle

							anchors.top: parent.top
							text: qsTr("Move to")
							font.bold: true
						}

						SearchTextInput {
							id: targetFilterInput

							anchors.top: targetsTitle.bottom
							anchors.topMargin: Style.marginS
							anchors.left: parent.left
							anchors.right: parent.right
							radius: Style.radiusM
							enabled: (transferDialog.targets.length > 0 || transferDialog.filterText !== "") && !transferDialog.isMoved
							placeHolderText: qsTr("Find a space")

							onSearchChanged: {
								transferDialog.filterTargets(targetFilterInput.text)
							}
						}

						Rectangle {
							anchors.top: targetFilterInput.bottom
							anchors.topMargin: Style.marginS
							anchors.left: parent.left
							anchors.right: parent.right
							anchors.bottom: parent.bottom
							radius: Style.radiusM
							color: Style.baseColor
							border.width: 1
							border.color: Style.borderColor
							clip: true

							BaseText {
								anchors.left: parent.left
								anchors.right: parent.right
								anchors.verticalCenter: parent.verticalCenter
								anchors.margins: Style.marginL
								visible: transferDialog.targets.length === 0
								horizontalAlignment: Text.AlignHCenter
								wrapMode: Text.WordWrap
								color: Style.inactiveTextColor
								text: transferDialog.isLoading
									? qsTr("Loading...")
									: transferDialog.filterText.trim() === ""
										? qsTr("There is no other space to move the documents to. Documents move between your organizations and your personal space.")
										: qsTr("Nothing found")
							}

							ListView {
								id: targetsList

								anchors.fill: parent
								anchors.margins: 1
								anchors.rightMargin: Style.marginM
								clip: true
								boundsBehavior: Flickable.StopAtBounds
								model: transferDialog.targets
								activeFocusOnTab: transferDialog.targets.length > 0 && !transferDialog.isMoving && !transferDialog.isMoved

								// The next portion of the organizations when the end of the loaded ones is reached
								onAtYEndChanged: {
									if (targetsList.atYEnd && targetsList.count > 0){
										transferDialog.loadMoreTargets()
									}
								}

								onModelChanged: {
									let selectedIndex = -1
									for (let i = 0; i < transferDialog.targets.length; i++){
										if (transferDialog.targets[i].id === transferDialog.selectedTargetId){
											selectedIndex = i
											break
										}
									}

									targetsList.currentIndex = selectedIndex >= 0 ? selectedIndex : (targetsList.count > 0 ? 0 : -1)
								}

								Keys.onPressed: {
									if (targetsList.count === 0){
										return
									}

									if (event.key === Qt.Key_Up){
										targetsList.currentIndex = Math.max(0, targetsList.currentIndex - 1)
										event.accepted = true
									}
									else if (event.key === Qt.Key_Down){
										if (targetsList.currentIndex === targetsList.count - 1){
											transferDialog.loadMoreTargets()
										}
										targetsList.currentIndex = Math.min(targetsList.count - 1, targetsList.currentIndex + 1)
										event.accepted = true
									}
									else if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space)
										&& targetsList.currentIndex >= 0){
										transferDialog.selectTarget(transferDialog.targets[targetsList.currentIndex])
										event.accepted = true
									}
								}

								delegate: Rectangle {
									id: targetRow

									readonly property bool selected: modelData.id === transferDialog.selectedTargetId
									readonly property bool focused: ListView.isCurrentItem && targetsList.activeFocus

									width: targetsList.width
									height: Style.controlHeightL
									color: targetRow.selected ? Style.selectedColor : (targetRowMouseArea.containsMouse ? Style.hover : "transparent")
									border.width: targetRow.focused ? 1 : 0
									border.color: Style.focusRingColor

									MouseArea {
										id: targetRowMouseArea

										anchors.fill: parent
										hoverEnabled: true
										enabled: !transferDialog.isMoving && !transferDialog.isMoved
										cursorShape: Qt.PointingHandCursor

										onClicked: {
											targetsList.currentIndex = index
											targetsList.forceActiveFocus()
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

							CustomScrollbar {
								z: targetsList.z + 1
								anchors.right: parent.right
								anchors.top: targetsList.top
								anchors.bottom: targetsList.bottom
								secondSize: Style.marginM
								targetItem: targetsList
							}
						}
					}

					// What happens to each document
					Item {
						width: parent.width - targetsPane.width - Style.marginXL
						height: parent.height

						BaseText {
							id: documentsTitle

							anchors.top: parent.top
							text: qsTr("Documents (%1)").arg(transferDialog.objectIds.length)
							font.bold: true
						}

						// A fixed height: the summary and the shares the transfer revokes
						Item {
							id: summaryItem

							anchors.top: documentsTitle.bottom
							anchors.topMargin: Style.marginS
							anchors.left: parent.left
							anchors.right: parent.right
							height: Style.controlHeightM

							BaseText {
								id: summaryText

								anchors.top: parent.top
								anchors.left: parent.left
								anchors.right: parent.right
								text: transferDialog.getSummaryText()
								color: transferDialog.errorText !== "" ? Style.errorTextColor : Style.textColor
								elide: Text.ElideRight
							}

							BaseText {
								anchors.top: summaryText.bottom
								anchors.left: parent.left
								anchors.right: parent.right
								visible: !transferDialog.isChecking && !transferDialog.isMoved && transferDialog.errorText === "" && transferDialog.sharesCount > 0
								text: qsTr("Shares to revoke: %1. The organizations they are shared with lose access.").arg(transferDialog.sharesCount)
								color: Style.errorTextColor
								font.pixelSize: Style.fontSizeS
								elide: Text.ElideRight
							}
						}

						Rectangle {
							anchors.top: summaryItem.bottom
							anchors.topMargin: Style.marginS
							anchors.left: parent.left
							anchors.right: parent.right
							anchors.bottom: parent.bottom
							radius: Style.radiusM
							color: Style.baseColor
							border.width: 1
							border.color: Style.borderColor
							clip: true

							ListView {
								id: documentsList

								anchors.fill: parent
								anchors.margins: 1
								anchors.rightMargin: Style.marginM
								clip: true
								boundsBehavior: Flickable.StopAtBounds
								model: transferDialog.documentRows

								delegate: Item {
									width: documentsList.width
									height: documentColumn.height + 2 * Style.marginS

									Column {
										id: documentColumn

										anchors.left: parent.left
										anchors.leftMargin: Style.marginM
										anchors.right: parent.right
										anchors.rightMargin: Style.marginM
										anchors.verticalCenter: parent.verticalCenter

										BaseText {
											width: parent.width
											text: modelData.name
											elide: Text.ElideRight
										}

										BaseText {
											width: parent.width
											visible: modelData.statusText !== ""
											text: modelData.statusText
											color: modelData.isProblem ? Style.errorTextColor : Style.inactiveTextColor
											font.pixelSize: Style.fontSizeS
											wrapMode: Text.WordWrap
										}
									}

									Rectangle {
										anchors.left: parent.left
										anchors.right: parent.right
										anchors.bottom: parent.bottom
										height: 1
										color: Style.borderColor
										visible: index < transferDialog.documentRows.length - 1
									}
								}
							}

							CustomScrollbar {
								z: documentsList.z + 1
								anchors.right: parent.right
								anchors.top: documentsList.top
								anchors.bottom: documentsList.bottom
								secondSize: Style.marginM
								targetItem: documentsList
							}
						}
					}
				}
			}
		}
	}

	GetUserOrganizationsInput {
		id: organizationsInput
	}

	GqlSdlRequestSender {
		id: organizationsSender

		gqlCommandId: ImtauthProfileSdlCommandIds.s_getUserOrganizations
		// Only the answer of the last text counts
		dropOutdatedResponses: true

		function onResult(data){
			transferDialog.takeOrganizations(data)
		}

		// The personal space can still be chosen
		function onError(message, type){
			transferDialog.takeOrganizations(null)
			transferDialog.errorText = message
		}
	}

	TransferDocumentsInput {
		id: transferInput
	}

	GqlSdlRequestSender {
		id: dryRunSender

		gqlCommandId: ImtbaseImtCollectionSdlCommandIds.s_transferDocuments
		permissionPath: transferDialog.permissionPaths[gqlCommandId] || ""
		requestType: 1

		function onResult(data){
			if (!transferDialog.finishCheck()){
				return
			}

			if (!data || (data.errorMessage && data.errorMessage !== "")){
				transferDialog.errorText = data && data.errorMessage ? data.errorMessage : qsTr("The documents could not be checked")
				transferDialog.documentRows = transferDialog.createSelectedRows()
				transferDialog.setReadyCount(0)
				return
			}

			transferDialog.errorText = ""
			transferDialog.readResult(data)
		}

		function onError(message, type){
			if (!transferDialog.finishCheck()){
				return
			}

			transferDialog.errorText = message
			transferDialog.documentRows = transferDialog.createSelectedRows()
			transferDialog.setReadyCount(0)
		}
	}

	GqlSdlRequestSender {
		id: moveSender

		gqlCommandId: ImtbaseImtCollectionSdlCommandIds.s_transferDocuments
		permissionPath: transferDialog.permissionPaths[gqlCommandId] || ""
		requestType: 1

		function onResult(data){
			transferDialog.isMoving = false
			transferDialog.setButtonEnabled(Enums.cancel, true)
			if (!data || (data.errorMessage && data.errorMessage !== "")){
				transferDialog.errorText = data && data.errorMessage ? data.errorMessage : qsTr("The documents could not be moved")
				transferDialog.setReadyCount(transferDialog.readyCount)
				return
			}

			transferDialog.readResult(data)
			transferDialog.isMoved = true
			if (transferDialog.movedCount > 0){
				transferDialog.documentsMoved(transferDialog.movedCount)
			}

			// Everything moved: nothing left to show
			if (transferDialog.stayCount === 0){
				transferDialog.finished(Enums.cancel)
				return
			}

			transferDialog.removeButton(Enums.ok)
			transferDialog.setButtonName(Enums.cancel, qsTr("Close"))
		}

		function onError(message, type){
			transferDialog.isMoving = false
			transferDialog.errorText = message
			transferDialog.setButtonEnabled(Enums.cancel, true)
			transferDialog.setReadyCount(transferDialog.readyCount)
		}
	}
}
