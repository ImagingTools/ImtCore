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
 * The dialog keeps its height for any number of documents and spaces: the lists scroll.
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
	// The names the list shows for objectIds, in their order
	property var objectNames: []
	property string documentName: ""
	property var permissionPaths: ({})

	// The spaces the documents can go to: [{id, name, tenantType, detail}]
	property var targets: []
	// The spaces matching the filter text
	property var filteredTargets: []
	property string filterText: ""
	readonly property int visibleTargetsCount: Math.min(Math.max(transferDialog.targets.length, 3), 6)
	property bool isLoading: true
	property string selectedTargetId: ""
	property string selectedTargetType: ""
	property string errorText: ""

	// The result of the dry run for the selected space
	property bool isChecking: false
	// The space of the dry run on its way; empty when none runs
	property string checkedTargetId: ""
	property int readyCount: 0
	property int sharesCount: 0
	// The documents that stay, by reason: [{reason, count, names}]
	property var skippedGroups: []
	readonly property bool isResultShown: transferDialog.selectedTargetId !== "" && !transferDialog.isChecking && transferDialog.errorText === ""

	// The names of objectNames by document ID
	property var objectNameMap: ({})

	signal transferRequested(string targetTenantId, string targetTenantType)

	Component.onCompleted: {
		addButton(Enums.ok, qsTr("Move"), false)
		addButton(Enums.cancel, qsTr("Cancel"), true)
	}

	onStarted: {
		transferDialog.setButtonEnabled(Enums.ok, false)
		transferDialog.objectNameMap = transferDialog.createObjectNameMap()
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

			targets.push({"id": id, "name": organization.name ? String(organization.name) : id, "tenantType": "Organization", "detail": transferDialog.getRoleName(organization.role ? String(organization.role) : "")})
		}

		return targets
	}

	function filterTargets(text){
		transferDialog.filterText = text
		let filter = text.trim().toLowerCase()
		let filteredTargets = []
		for (let i = 0; i < transferDialog.targets.length; i++){
			let target = transferDialog.targets[i]
			if (filter === "" || String(target.name).toLowerCase().indexOf(filter) >= 0 || String(target.detail).toLowerCase().indexOf(filter) >= 0){
				filteredTargets.push(target)
			}
		}

		transferDialog.filteredTargets = filteredTargets
	}

	function selectTarget(target){
		transferDialog.selectedTargetId = target.id
		transferDialog.selectedTargetType = target.tenantType
		transferDialog.errorText = ""
		transferDialog.setResult(0, 0, [])
		transferDialog.isChecking = true

		// One dry run at a time: the running one asks again for the space chosen meanwhile
		if (transferDialog.checkedTargetId === ""){
			transferDialog.checkSelectedTarget()
		}
	}

	function checkSelectedTarget(){
		transferDialog.checkedTargetId = transferDialog.selectedTargetId

		dryRunInput.m_collectionId = transferDialog.collectionId
		dryRunInput.m_objectIds = transferDialog.objectIds
		dryRunInput.m_targetTenantId = transferDialog.selectedTargetId
		dryRunInput.m_targetTenantType = transferDialog.selectedTargetType
		dryRunInput.m_dryRun = true
		dryRunSender.send(dryRunInput)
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

	function setResult(readyCount, sharesCount, skippedGroups){
		transferDialog.readyCount = readyCount
		transferDialog.sharesCount = sharesCount
		transferDialog.skippedGroups = skippedGroups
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

	// The name of the document from the server, else the one the list shows
	function getDocumentName(item){
		if (item.name){
			return String(item.name)
		}

		let name = transferDialog.objectNameMap[String(item.objectId)]

		return name ? name : qsTr("Unnamed document")
	}

	function readResult(data){
		let readyCount = 0
		let sharesCount = 0
		let groups = []
		let groupIndexes = {}
		let items = data && data.items ? data.items : []
		for (let i = 0; i < items.length; i++){
			let item = items[i]
			if (String(item.status) === "Ready"){
				readyCount++
				sharesCount += item.sharesCount ? Number(item.sharesCount) : 0
				continue
			}

			let reason = item.reason ? String(item.reason) : qsTr("Not moved")
			if (groupIndexes[reason] === undefined){
				groupIndexes[reason] = groups.length
				groups.push({"reason": reason, "count": 0, "nameList": []})
			}

			let group = groups[groupIndexes[reason]]
			group.count++
			if (group.nameList.length < 5){
				group.nameList.push(transferDialog.getDocumentName(item))
			}
		}

		// A few names per reason, whatever the number of documents
		let skippedGroups = []
		for (let i = 0; i < groups.length; i++){
			let names = groups[i].nameList.join(", ")
			if (groups[i].count > groups[i].nameList.length){
				names = qsTr("%1 and %2 more").arg(names).arg(groups[i].count - groups[i].nameList.length)
			}

			skippedGroups.push({"reason": groups[i].reason, "count": groups[i].count, "names": names})
		}

		transferDialog.setResult(readyCount, sharesCount, skippedGroups)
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

				spacing: Style.marginM

				BaseText {
					text: qsTr("Move to")
					font.bold: true
				}

				BaseText {
					width: parent.width
					text: AuthorizationController.loggedUserIsSuperuser()
						? qsTr("The documents keep their IDs and leave this space.")
						: qsTr("Only the documents you created can be moved. They keep their IDs and leave this space.")
					color: Style.inactiveTextColor
					font.pixelSize: Style.fontSizeS
					wrapMode: Text.WordWrap
				}

				SearchTextInput {
					id: targetFilterInput

					width: parent.width
					radius: Style.radiusM
					enabled: transferDialog.targets.length > 0
					placeHolderText: qsTr("Find a space")

					onSearchChanged: {
						transferDialog.filterTargets(targetFilterInput.text)
					}
				}

				// The list keeps its height, so the dialog does not jump while the user picks a space
				Rectangle {
					width: parent.width
					height: transferDialog.visibleTargetsCount * Style.controlHeightL + 2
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
						visible: transferDialog.filteredTargets.length === 0
						horizontalAlignment: Text.AlignHCenter
						wrapMode: Text.WordWrap
						color: Style.inactiveTextColor
						text: transferDialog.isLoading
							? qsTr("Loading...")
							: transferDialog.targets.length === 0
								? qsTr("There is no other space to move the documents to. Documents move between your organizations and your personal space.")
								: qsTr("Nothing found")
					}

					ListView {
						id: targetsList

						anchors.fill: parent
						anchors.margins: 1
						clip: true
						boundsBehavior: Flickable.StopAtBounds
						model: transferDialog.filteredTargets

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
								visible: index < transferDialog.filteredTargets.length - 1
							}
						}
					}
				}

				// What the transfer does with the documents in the chosen space; a fixed height for any number of documents
				Item {
					width: parent.width
					height: 6 * Style.controlHeightM

					Column {
						id: summaryColumn

						anchors.top: parent.top
						anchors.left: parent.left
						anchors.right: parent.right
						spacing: Style.marginS

						BaseText {
							width: parent.width
							text: transferDialog.errorText !== ""
								? transferDialog.errorText
								: transferDialog.selectedTargetId === ""
									? qsTr("Choose where to move the documents.")
									: transferDialog.isChecking
										? qsTr("Checking the documents...")
										: qsTr("Documents to move: %1 of %2").arg(transferDialog.readyCount).arg(transferDialog.objectIds.length)
							color: transferDialog.errorText !== "" ? Style.errorTextColor : (transferDialog.selectedTargetId === "" ? Style.inactiveTextColor : Style.textColor)
							font.bold: transferDialog.errorText === "" && transferDialog.selectedTargetId !== ""
							wrapMode: Text.WordWrap
							maximumLineCount: 3
							elide: Text.ElideRight
						}

						BaseText {
							width: parent.width
							visible: transferDialog.isResultShown && transferDialog.sharesCount > 0
							text: qsTr("Shares to revoke: %1. The organizations they are shared with lose access.").arg(transferDialog.sharesCount)
							color: Style.errorTextColor
							wrapMode: Text.WordWrap
						}

						BaseText {
							width: parent.width
							visible: transferDialog.isResultShown && transferDialog.readyCount > 0
							text: qsTr("Links of other documents to the moved ones show as unavailable until those documents are moved as well. Tags and groups of this space are not available in the new one.")
							color: Style.inactiveTextColor
							font.pixelSize: Style.fontSizeS
							wrapMode: Text.WordWrap
						}
					}

					// The documents that stay, by reason
					ListView {
						id: skippedList

						anchors.top: summaryColumn.bottom
						anchors.topMargin: Style.marginS
						anchors.left: parent.left
						anchors.right: parent.right
						anchors.bottom: parent.bottom
						clip: true
						boundsBehavior: Flickable.StopAtBounds
						spacing: Style.marginS
						visible: transferDialog.isResultShown
						model: transferDialog.skippedGroups

						delegate: Column {
							width: skippedList.width

							BaseText {
								width: parent.width
								text: qsTr("%1: %2").arg(modelData.reason).arg(modelData.count)
								font.pixelSize: Style.fontSizeS
								elide: Text.ElideRight
							}

							BaseText {
								width: parent.width
								text: modelData.names
								color: Style.inactiveTextColor
								font.pixelSize: Style.fontSizeS
								elide: Text.ElideRight
							}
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
			transferDialog.filterTargets(transferDialog.filterText)
		}

		function onError(message, type){
			transferDialog.isLoading = false
			transferDialog.targets = transferDialog.readTargets(null)
			transferDialog.filterTargets(transferDialog.filterText)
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
			if (!transferDialog.finishCheck()){
				return
			}

			if (!data || (data.errorMessage && data.errorMessage !== "")){
				transferDialog.errorText = data && data.errorMessage ? data.errorMessage : qsTr("The documents could not be checked")
				transferDialog.setResult(0, 0, [])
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
			transferDialog.setResult(0, 0, [])
		}
	}
}
