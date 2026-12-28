// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtcolgui 1.0
import imtauthgui 1.0

/**
 * ContractAudiencePage
 *
 * The list of the users of a contract with people and their answers to its terms.
 * A page of ContractView: the list can have tens of thousands of users, so it is read a page at a time, searched and
 * counted by the server. The organization adds its members and the users it created: chosen one by one, named by
 * their logins or e-mail addresses, or all the users it created at once; it takes users out of the list.
 */
Item {
	id: audiencePage

	anchors.fill: parent

	// ContractView
	property var editor: null

	readonly property var apiClient: audiencePage.editor ? audiencePage.editor.contractsApiClient : null
	readonly property var __contract: audiencePage.editor ? audiencePage.editor.contract : null
	readonly property string contractKey: audiencePage.__contract !== null ? (audiencePage.__contract.id || "") : ""
	readonly property string tenantKey: audiencePage.editor ? audiencePage.editor.tenantId : ""
	readonly property bool canRead: !!audiencePage.editor && audiencePage.editor.canViewMembers === true
	readonly property bool canChange: !!audiencePage.editor && audiencePage.editor.canEditAudience === true
	readonly property string scopeKey: audiencePage.canRead && audiencePage.tenantKey !== "" && audiencePage.contractKey !== ""
		? JSON.stringify([audiencePage.tenantKey, audiencePage.contractKey]) : ""
	readonly property bool __isAcceptanceRequired: audiencePage.__contract !== null && audiencePage.__contract.personalAcceptanceRequired === true
	// A refusal is an answer too
	readonly property bool __canRemind: audiencePage.canChange && audiencePage.editor.isConcluded === true
		&& audiencePage.__audienceCount > audiencePage.__acceptedCount + audiencePage.__declinedCount

	property var userRows: []
	// The users the search and the answer select, of every page
	property int __totalCount: 0
	property int __audienceCount: 0
	property int __acceptedCount: 0
	property int __declinedCount: 0
	readonly property int __pageSize: 50
	readonly property int __candidateItemWidth: 360
	property int __offset: 0
	property string __text: ""
	// Empty for every answer
	property string __state: ""
	property bool __loading: false
	property bool __refreshNeeded: false
	property int __requestGeneration: 0
	// A change of the list is running: the next waits for its answer
	property bool __changing: false
	// The acceptance of the users added: -1 as the contract, 1 they must accept, 0 signed automatically
	property int acceptanceChoice: -1

	// The editor asks for it when the page is made and after every read of the contract: these and the change of the
	// contract in the same round give one read
	function updateGui() {
		Qt.callLater(audiencePage.__updateIfVisible)
	}

	function __read() {
		if (!audiencePage.apiClient || audiencePage.scopeKey === "")
			return
		if (audiencePage.__loading) {
			audiencePage.__refreshNeeded = true
			return
		}
		audiencePage.__loading = true
		var generation = ++audiencePage.__requestGeneration
		var scope = audiencePage.scopeKey
		var client = audiencePage.apiClient
		var offset = audiencePage.__offset
		var request = {"text": audiencePage.__text, "state": audiencePage.__state, "offset": offset, "count": audiencePage.__pageSize}
		client.fetchContractAudience(audiencePage.tenantKey, audiencePage.contractKey, request, function(data, errorText) {
			if (!audiencePage || generation !== audiencePage.__requestGeneration || scope !== audiencePage.scopeKey
					|| client !== audiencePage.apiClient)
				return
			audiencePage.__loading = false
			var refreshNeeded = audiencePage.__refreshNeeded
			audiencePage.__refreshNeeded = false
			if (data) {
				audiencePage.__totalCount = data.totalCount
				audiencePage.__audienceCount = data.audienceCount
				audiencePage.__acceptedCount = data.acceptedCount
				audiencePage.__declinedCount = data.declinedCount
				audiencePage.userRows = audiencePage.__rowsOf(data.users)
				// The page is past the end after a removal: the last page is read
				if (offset > 0 && offset >= audiencePage.__totalCount) {
					audiencePage.__offset = Math.floor(Math.max(0, audiencePage.__totalCount - 1) / audiencePage.__pageSize) * audiencePage.__pageSize
					refreshNeeded = true
				}
			} else {
				audiencePage.__clearRows()
				if (errorText)
					PopupManager.addErrorMessage(errorText, true)
			}
			if (refreshNeeded)
				audiencePage.__read()
		})
	}

	function __clearRows() {
		audiencePage.userRows = []
		audiencePage.__totalCount = 0
		audiencePage.__audienceCount = 0
		audiencePage.__acceptedCount = 0
		audiencePage.__declinedCount = 0
	}

	function __resetRead() {
		audiencePage.__requestGeneration++
		audiencePage.__loading = false
		audiencePage.__refreshNeeded = false
		audiencePage.__offset = 0
		audiencePage.__clearRows()
	}

	function __updateIfVisible() {
		if (audiencePage.visible)
			audiencePage.__read()
	}

	function __resetScope() {
		audiencePage.__resetRead()
		// The answer of a change of the former scope is ignored: the next change does not wait for it
		audiencePage.__changing = false
		// The client and the scope can change in the same round of bindings.
		Qt.callLater(audiencePage.__updateIfVisible)
	}

	onScopeKeyChanged: audiencePage.__resetScope()
	onApiClientChanged: audiencePage.__resetScope()

	onVisibleChanged: {
		if (audiencePage.visible)
			audiencePage.updateGui()
	}

	// An answer of a user of the list is read at once
	function __onNotificationsReceived(items) {
		for (var i = 0; i < items.length; i++) {
			var isAnswer = items[i].typeId === "imtauth.ContractTermsAccepted" || items[i].typeId === "imtauth.ContractTermsRefused"
			if (isAnswer && items[i].subjectId === audiencePage.contractKey) {
				audiencePage.updateGui()
				return
			}
		}
	}

	Component.onCompleted: Events.subscribeEvent("NotificationsReceived", audiencePage.__onNotificationsReceived)
	Component.onDestruction: Events.unSubscribeEvent("NotificationsReceived", audiencePage.__onNotificationsReceived)

	// The search starts again from the first page
	function setFilter(text, state) {
		if (audiencePage.__text === text && audiencePage.__state === state)
			return
		audiencePage.__text = text
		audiencePage.__state = state
		audiencePage.__offset = 0
		audiencePage.__read()
	}

	function __rowsOf(users) {
		var rows = []
		for (var i = 0; i < users.length; i++) {
			var user = users[i]
			var hasOwnAcceptance = user.acceptanceRequired === true || user.acceptanceRequired === false
			var isAnswerNeeded = hasOwnAcceptance ? user.acceptanceRequired : audiencePage.__isAcceptanceRequired
			rows.push({"id": user.userId,
					   "user": user.userName || user.userId,
					   "acceptance": ContractTexts.audienceAcceptanceText(hasOwnAcceptance ? user.acceptanceRequired : null, audiencePage.__isAcceptanceRequired),
					   "state": user.state === "Pending" && !isAnswerNeeded ? qsTr("Not needed") : ContractTexts.memberStateText(user.state),
					   "answer": user.state || "",
					   "answered": ContractTexts.dateText(user.answeredAt),
					   "comment": user.comment || "",
					   "source": ContractTexts.audienceSourceText(user.source),
					   "added": ContractTexts.dateText(user.addedAt)})
		}
		return rows
	}

	// --- Changes of the list ---

	// The import dialog waits for the answer: it tells what became of the import itself
	property bool __importDialogWaits: false

	readonly property Component __importDialogComp: importDialogComp

	// The answer of an import; change is null when the server refused it
	signal importAnswered(var change, string errorText)

	// The dialog keeps the names that were not found, any other answer is told as of every change
	function __importCallback() {
		var scope = audiencePage.scopeKey
		var tell = audiencePage.__changeCallback()
		return function(change, errorText) {
			if (!audiencePage || scope !== audiencePage.scopeKey)
				return
			var needsCorrection = !change || (change.notFound || []).length > 0
			if (!audiencePage.__importDialogWaits || !needsCorrection)
				tell(change, errorText)
			else {
				audiencePage.__changing = false
				if (change)
					audiencePage.__read()
			}
			audiencePage.importAnswered(change, errorText || "")
		}
	}

	// The answer of a change: what it did is told, the list is read again
	function __changeCallback() {
		var scope = audiencePage.scopeKey
		return function(change, errorText) {
			if (!audiencePage || scope !== audiencePage.scopeKey)
				return
			audiencePage.__changing = false
			if (!change) {
				PopupManager.addErrorMessage(errorText || qsTr("The list of the users was not changed"), true)
				return
			}
			var text = ContractTexts.audienceChangeText(change)
			if ((change.notFound || []).length > 0)
				PopupManager.addWarningMessage(text, true)
			else
				PopupManager.addInfoMessage(text, true)
			audiencePage.__read()
		}
	}

	function addUsers(userIds) {
		if (!audiencePage.canChange || audiencePage.__changing || userIds.length === 0)
			return
		audiencePage.__changing = true
		audiencePage.apiClient.addContractAudience(audiencePage.tenantKey, audiencePage.contractKey,
												  {"userIds": userIds, "acceptanceRequired": audiencePage.acceptanceChoice}, audiencePage.__changeCallback())
	}

	function addAllCreatedUsers() {
		if (!audiencePage.canChange || audiencePage.__changing)
			return
		audiencePage.__changing = true
		audiencePage.apiClient.addContractAudience(audiencePage.tenantKey, audiencePage.contractKey,
												  {"allCreatedUsers": true, "acceptanceRequired": audiencePage.acceptanceChoice}, audiencePage.__changeCallback())
	}

	function importUsers(text) {
		if (!audiencePage.canChange || audiencePage.__changing || text.trim() === "")
			return
		audiencePage.__changing = true
		audiencePage.apiClient.importContractAudience(audiencePage.tenantKey, audiencePage.contractKey, text, audiencePage.acceptanceChoice,
													 audiencePage.__importCallback())
	}

	function removeUser(userId) {
		if (!audiencePage.canChange || audiencePage.__changing || userId === "")
			return
		audiencePage.__changing = true
		audiencePage.apiClient.removeContractAudience(audiencePage.tenantKey, audiencePage.contractKey, [userId], audiencePage.__changeCallback())
	}

	// What the removal of a user who answered takes away; empty for a user who did not answer
	function removalWarningText(userName, answer) {
		if (answer === "Accepted")
			return qsTr("%1 accepted the contract. Removed from the list, the user loses the permissions of the contract, and the documents the user shared under it are suspended. Added again, the user answers anew.").arg(userName)
		if (answer === "Declined")
			return qsTr("%1 refused the contract. Removed from the list, the answer is forgotten: added again, the user answers anew.").arg(userName)
		return ""
	}

	// A user who answered is removed after a confirmation, the others at once
	function requestRemoveUser(userId, userName, answer) {
		if (!audiencePage.canChange || audiencePage.__changing || userId === "")
			return
		var warning = audiencePage.removalWarningText(userName, answer)
		if (warning === "") {
			audiencePage.removeUser(userId)
			return
		}
		ModalDialogManager.openDialog(removeUserDialogComp, {"userId": userId, "message": warning})
	}

	ContractAudienceCandidateDataProvider {
		id: candidatesProvider
		contractsApiClient: audiencePage.apiClient
		tenantId: audiencePage.tenantKey
		contractId: audiencePage.contractKey
	}

	ChoiceModel {
		id: acceptanceChoices
		Component.onCompleted: {
			acceptanceChoices.fill(ContractTexts.audienceAcceptanceItems(), "id", "name", "-1")
		}
	}

	ChoiceModel {
		id: stateChoices
		Component.onCompleted: {
			stateChoices.fill(ContractTexts.audienceStateItems(), "id", "name", "All")
		}
	}

	// The search waits until the user stops typing
	Timer {
		id: searchTimer
		interval: 400
		onTriggered: {
			var state = stateChoices.idAt(stateCb.currentIndex)
			audiencePage.setFilter(searchInput.text.trim(), state === "All" ? "" : state)
		}
	}

	Column {
		id: headerColumn

		anchors.top: parent.top
		anchors.topMargin: Style.marginXL
		anchors.left: parent.left
		anchors.leftMargin: Style.marginXL
		anchors.right: parent.right
		anchors.rightMargin: Style.marginXL

		spacing: Style.marginM

		Item {
			width: parent.width
			height: Math.max(summaryColumn.height, changeButtons.height)

			Column {
				id: summaryColumn

				anchors.left: parent.left
				anchors.right: changeButtons.left
				anchors.rightMargin: Style.marginL
				anchors.verticalCenter: parent.verticalCenter

				spacing: Style.marginXS

				BaseText {
					objectName: "ContractAudienceSummary"
					width: parent.width
					wrapMode: Text.WordWrap
					text: (audiencePage.__audienceCount === 1 ? qsTr("1 user") : qsTr("%1 users").arg(audiencePage.__audienceCount))
						  + " · " + qsTr("accepted by %1").arg(audiencePage.__acceptedCount)
						  + " · " + qsTr("refused by %1").arg(audiencePage.__declinedCount)
					font.pixelSize: Style.fontSizeM
					font.bold: true
					color: Style.textColor
				}

				BaseText {
					width: parent.width
					wrapMode: Text.WordWrap
					text: audiencePage.__isAcceptanceRequired
						  ? qsTr("Each user gets the permissions of the list after accepting the terms.")
						  : qsTr("The users get the permissions of the list while the contract is in force; a user may refuse it.")
					font.pixelSize: Style.fontSizeS
					color: Style.inactiveTextColor
				}
			}

			Row {
				id: changeButtons
				anchors.right: parent.right
				anchors.verticalCenter: parent.verticalCenter
				spacing: Style.marginS
				visible: audiencePage.canChange

				ComboBox {
					id: acceptanceCb
					objectName: "ContractAudienceAcceptance"
					width: Style.sizeHintXXS
					height: Style.controlHeightM
					model: acceptanceChoices
					currentIndex: 0
					tooltipText: qsTr("Whether the users added must accept the terms")

					onCurrentIndexChanged: {
						var id = acceptanceChoices.idAt(acceptanceCb.currentIndex)
						audiencePage.acceptanceChoice = id === "" ? -1 : Number(id)
					}
				}

				Button {
					id: addButton
					objectName: "ContractAudienceAdd"
					variant: "primary"
					text: qsTr("Add users...")
					enabled: !audiencePage.__changing
					onClicked: {
						// The list opens leftwards from the right edge of the button, which stands at the right edge of the dialog
						let point = addButton.mapToItem(null, addButton.width, addButton.height)
						let popupWidth = audiencePage.__candidateItemWidth + 2 * Style.marginL
						ModalDialogManager.openDialog(candidatesPopupComp, {"x": point.x - popupWidth, "y": point.y})
					}
				}

				Button {
					objectName: "ContractAudienceImport"
					text: qsTr("Import...")
					enabled: !audiencePage.__changing
					onClicked: {
						ModalDialogManager.openDialog(importDialogComp, {})
					}
				}

				Button {
					objectName: "ContractAudienceAddCreated"
					text: qsTr("All created users")
					tooltipText: qsTr("Every user the organization created, also the ones it creates later by hand only")
					enabled: !audiencePage.__changing
					onClicked: {
						ModalDialogManager.openDialog(createdUsersDialogComp, {})
					}
				}
			}
		}

		Row {
			spacing: Style.marginM

			CustomTextField {
				id: searchInput
				objectName: "ContractAudienceSearch"
				width: Style.sizeHintXS
				height: Style.controlHeightM
				placeHolderText: qsTr("Search by name")
				onTextChanged: {
					searchTimer.restart()
				}
			}

			ComboBox {
				id: stateCb
				objectName: "ContractAudienceState"
				width: Style.sizeHintXXS
				height: Style.controlHeightM
				model: stateChoices
				currentIndex: 0
				onCurrentIndexChanged: {
					searchTimer.restart()
				}
			}

			Button {
				objectName: "ContractAudienceRemind"
				visible: audiencePage.__canRemind
				enabled: audiencePage.editor ? !audiencePage.editor.isBusy : false
				text: qsTr("Remind")
				tooltipText: qsTr("The users who must accept the terms and have not answered are reminded")
				onClicked: {
					audiencePage.editor.run("RemindContractMembers", "")
				}
			}
		}
	}

	Table {
		id: usersTable

		anchors.top: headerColumn.bottom
		anchors.topMargin: Style.marginM
		anchors.left: parent.left
		anchors.leftMargin: Style.marginXL
		anchors.right: parent.right
		anchors.rightMargin: Style.marginXL
		anchors.bottom: pageControls.visible ? pageControls.top : parent.bottom
		anchors.bottomMargin: Style.marginXL

		selectable: false
		elements: audiencePage.userRows
	}

	BaseText {
		id: emptyText
		objectName: "ContractAudienceEmpty"
		anchors.centerIn: usersTable
		width: usersTable.width - 2 * Style.marginXL
		horizontalAlignment: Text.AlignHCenter
		wrapMode: Text.WordWrap
		visible: !audiencePage.__loading && audiencePage.__totalCount === 0
		text: audiencePage.__text !== "" || audiencePage.__state !== ""
			  ? qsTr("No user of the list matches")
			  : audiencePage.canChange
				? qsTr("The list is empty. Add users one by one, import their logins or e-mails, or add all the users your organization created.")
				: qsTr("The list is empty")
		font.pixelSize: Style.fontSizeM
		color: Style.inactiveTextColor
	}

	Row {
		id: pageControls
		anchors.right: parent.right
		anchors.rightMargin: Style.marginXL
		anchors.bottom: parent.bottom
		anchors.bottomMargin: Style.marginL
		spacing: Style.marginM
		visible: audiencePage.__totalCount > audiencePage.__pageSize

		BaseText {
			anchors.verticalCenter: parent.verticalCenter
			text: qsTr("%1–%2 of %3").arg(audiencePage.__offset + 1)
				.arg(Math.min(audiencePage.__offset + audiencePage.__pageSize, audiencePage.__totalCount)).arg(audiencePage.__totalCount)
			font.pixelSize: Style.fontSizeS
			color: Style.inactiveTextColor
		}
		Button {
			text: qsTr("Previous")
			enabled: !audiencePage.__loading && audiencePage.__offset > 0
			onClicked: {
				audiencePage.__offset = Math.max(0, audiencePage.__offset - audiencePage.__pageSize)
				audiencePage.__read()
			}
		}
		Button {
			text: qsTr("Next")
			enabled: !audiencePage.__loading && audiencePage.__offset + audiencePage.__pageSize < audiencePage.__totalCount
			onClicked: {
				audiencePage.__offset += audiencePage.__pageSize
				audiencePage.__read()
			}
		}
	}

	TableHeaders {
		id: usersHeaders

		Component.onCompleted: {
			addHeader("user", qsTr("User"), false, false)
			addHeader("acceptance", qsTr("Acceptance"), false, false)
			addHeader("state", qsTr("Answer"), false, false)
			addHeader("answered", qsTr("Answered"), false, false)
			addHeader("comment", qsTr("Reason"), false, false)
			addHeader("source", qsTr("Added"), false, false)
			addHeader("added", qsTr("Added on"), false, false)
			addHeader("actions", "", false, false)
			usersTable.setColumnContentById("actions", userActionsComp)
			usersTable.headers = usersHeaders
			// The acceptance is the longest text
			usersTable.setColumnWidthPercent("user", 18)
			usersTable.setColumnWidthPercent("acceptance", 22)
			usersTable.setColumnWidthPercent("state", 10)
			usersTable.setColumnWidthPercent("answered", 10)
			usersTable.setColumnWidthPercent("comment", 13)
			usersTable.setColumnWidthPercent("source", 12)
			usersTable.setColumnWidthPercent("added", 10)

			// The button needs its own width only, the rest goes to the text columns
			usersTable.setWidth()
			let actionsIndex = usersTable.getHeaderIndex("actions")
			if (actionsIndex >= 0 && usersTable.widthDecorator.getItemsCount() > actionsIndex){
				usersTable.widthDecorator.setData("Width", Style.controlHeightM + Style.marginM, actionsIndex)
				usersTable.widthDecorator.setData("WidthPercent", -1, actionsIndex)
				usersTable.setWidth()
			}
		}
	}

	Component {
		id: userActionsComp

		TableCellDelegateBase {
			id: userActions

			readonly property var rowData: userActions.getRowData()
			readonly property string userId: userActions.rowData ? (userActions.rowData.id || "") : ""

			ToolButton {
				anchors.centerIn: parent
				visible: audiencePage.canChange && userActions.userId !== ""
				enabled: !audiencePage.__changing
				tooltipText: qsTr("Remove from the list")
				iconSource: "qrc:/" + Style.getIconPath("Icons/Delete", Icon.State.On, Icon.Mode.Normal)
				decorator: Component {
					ToolButtonDecorator {
						color: "transparent"
						icon.width: Style.iconSizeXS
					}
				}

				onClicked: {
					audiencePage.requestRemoveUser(userActions.userId, userActions.rowData.user, userActions.rowData.answer)
				}
			}
		}
	}

	// The members of the organization and the users it created, searched on the server; the ticked ones are added
	Component {
		id: candidatesPopupComp

		FilterableSelectPopup {
			id: candidatesPopup

			property var chosenIds: []

			dataProvider: candidatesProvider
			itemWidth: audiencePage.__candidateItemWidth
			showCheckBox: true
			showSelectedGroup: false
			filterPlaceholder: qsTr("Search by name")
			emptyText: qsTr("No user to add")

			headerComponent: Component {
				BaseText {
					text: qsTr("Users to add")
					font.pixelSize: Style.fontSizeM
					font.bold: true
					elide: Text.ElideRight
				}
			}

			footerComponent: Component {
				Item {
					height: addChosenButton.height

					property Item keyboardItem: addChosenButton

					Button {
						id: addChosenButton
						anchors.right: parent.right
						text: qsTr("Add")
						variant: "primary"
						enabled: candidatesPopup.chosenIds.length > 0
						onClicked: {
							audiencePage.addUsers(candidatesPopup.chosenIds)
							candidatesPopup.closePopup()
						}
					}
				}
			}

			onSelectionChanged: {
				candidatesPopup.chosenIds = selectedIds.slice()
			}
		}
	}

	// Users named by their logins or e-mail addresses. The dialog stays until every name was found: the found users are
	// added, the other names stay in the field to be corrected or removed
	Component {
		id: importDialogComp

		Dialog {
			id: importDialog

			width: Math.max(Style.sizeHintM, Math.min(ModalDialogManager.activeView.width - 100, Style.sizeHintXL))
			title: qsTr("Import users")
			notClosingButtons: Enums.ok

			property bool isImporting: false
			// What became of the last import, with the names it did not find in the field
			property string note: ""
			property bool isRefused: false

			onStarted: {
				addButton(Enums.ok, qsTr("Add"), false, false, "primary")
				addButton(Enums.cancel, qsTr("Cancel"), true)
			}

			Component.onDestruction: {
				if (audiencePage && importDialog.isImporting)
					audiencePage.__importDialogWaits = false
			}

			onFinished: {
				if (buttonId !== Enums.ok || !importDialog.contentItem || importDialog.isImporting || audiencePage.__changing)
					return
				importDialog.setImporting(true)
				audiencePage.importUsers(importDialog.contentItem.text)
				// Not sent, e.g. the right to change the list is gone
				if (!audiencePage.__changing)
					importDialog.setImporting(false)
			}

			function setImporting(isImporting) {
				importDialog.isImporting = isImporting
				audiencePage.__importDialogWaits = isImporting
				importDialog.updateButton()
			}

			function updateButton() {
				if (importDialog.buttons && importDialog.contentItem)
					importDialog.buttons.setButtonState(Enums.ok, !importDialog.isImporting && importDialog.contentItem.text.trim() !== "")
			}

			function closeNow() {
				importDialog.notClosingButtons = 0
				importDialog.finished(Enums.close)
			}

			Connections {
				target: audiencePage

				function onImportAnswered(change, errorText) {
					if (!importDialog.isImporting)
						return
					importDialog.setImporting(false)
					var notFound = change ? (change.notFound || []) : []
					if (change && notFound.length === 0) {
						importDialog.closeNow()
						return
					}
					importDialog.isRefused = !change
					importDialog.note = change ? ContractTexts.importRemainderText(change)
											   : (errorText || qsTr("The list of the users was not changed"))
					if (change)
						importDialog.contentItem.setText(notFound.join("\n"))
					importDialog.updateButton()
				}

				// The names were typed for another contract, or the right to its list is gone
				function onScopeKeyChanged() {
					importDialog.closeNow()
				}
			}

			contentComp: Component {
				Item {
					id: importContent

					width: importDialog.width
					height: importColumn.height + 2 * Style.marginXL

					readonly property string text: importInput.text

					onTextChanged: {
						importDialog.updateButton()
					}

					function setText(text) {
						importInput.text = text
					}

					Column {
						id: importColumn

						anchors.top: parent.top
						anchors.topMargin: Style.marginXL
						anchors.left: parent.left
						anchors.leftMargin: Style.marginXL
						anchors.right: parent.right
						anchors.rightMargin: Style.marginXL

						spacing: Style.marginL

						BaseText {
							width: parent.width
							wrapMode: Text.WordWrap
							text: qsTr("The logins or e-mail addresses of the users, one per line or separated by commas or semicolons. Only the members of the organization, the users it created and the users connected to it are added.")
							font.pixelSize: Style.fontSizeS
							color: Style.inactiveTextColor
						}

						TextEditCustom {
							id: importInput
							objectName: "ContractAudienceImportText"
							width: parent.width
							height: 8 * Style.controlHeightS
							isDinamicHeight: false
							readOnly: importDialog.isImporting
							placeHolderText: qsTr("anna@example.com\nboris")
						}

						InfoNoteView {
							objectName: "ContractAudienceImportNote"
							width: parent.width
							text: importDialog.note
							tone: importDialog.isRefused ? "danger" : "attention"
						}
					}
				}
			}
		}
	}

	Component {
		id: removeUserDialogComp

		MessageDialog {
			id: removeUserDialog

			property string userId: ""

			title: qsTr("Remove from the list")
			destructive: true

			onFinished: {
				if (buttonId == Enums.yes)
					audiencePage.removeUser(removeUserDialog.userId)
			}
		}
	}

	Component {
		id: createdUsersDialogComp

		MessageDialog {
			id: createdUsersDialog
			title: qsTr("Add all created users")
			message: qsTr("Every user your organization created is added to the list. Users the list has already stay as they are.")

			onFinished: {
				if (buttonId == Enums.yes)
					audiencePage.addAllCreatedUsers()
			}
		}
	}
}
