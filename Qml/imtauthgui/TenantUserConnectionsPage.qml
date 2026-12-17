// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtauthgui 1.0

/**
 * TenantUserConnectionsPage
 *
 * Users tab of the partners of the TenantEditor: the users connected to the organization without being its members.
 * The organization may add them to its contracts with people; a connection gives it no access to their data.
 * The users ask by the connection code or through the directory, the organization invites them by their login or
 * e-mail and answers their requests. The users the organization created stay connected for ever.
 * Both lists are read a page at a time, searched by the name of the user and counted by the server.
 */
Item {
	id: usersPage

	// UserConnectionsApiClient
	property var apiClient: null
	property string tenantId: ""
	// TenantEditorStateManager
	property var stateManager: null

	readonly property bool canConnect: usersPage.stateManager ? usersPage.stateManager.canConnectOrganization : false
	readonly property bool canRemove: usersPage.stateManager ? usersPage.stateManager.canRemoveOrganizationConnection : false

	property var requestRows: []
	property var connectionRows: []
	property int __requestsTotal: 0
	property int __connectionsTotal: 0
	readonly property int __pageSize: 50
	property int __requestsOffset: 0
	property int __connectionsOffset: 0
	property string __text: ""
	property bool __loading: false
	property bool __refreshNeeded: false
	property int __requestGeneration: 0
	// A command is being sent: the next waits for it
	property bool busy: false

	// After every read: the count of the requests and invitations waiting; the badge counts the requests itself
	signal pendingCountRead(int count)

	// Both lists are read together; a second reading waits for the first
	function updateGui() {
		if (!usersPage.apiClient || usersPage.tenantId === "")
			return
		if (usersPage.__loading) {
			usersPage.__refreshNeeded = true
			return
		}
		usersPage.__loading = true
		var generation = ++usersPage.__requestGeneration
		var client = usersPage.apiClient
		var tenantId = usersPage.tenantId
		var requestsOffset = usersPage.__requestsOffset
		var connectionsOffset = usersPage.__connectionsOffset
		var answers = 0
		var finish = function() {
			answers++
			if (answers < 2)
				return
			usersPage.__loading = false
			var refreshNeeded = usersPage.__refreshNeeded
			usersPage.__refreshNeeded = false
			// A page is past the end after a change: the last page is read
			if (requestsOffset > 0 && requestsOffset >= usersPage.__requestsTotal) {
				usersPage.__requestsOffset = usersPage.__lastPageOffset(usersPage.__requestsTotal)
				refreshNeeded = true
			}
			if (connectionsOffset > 0 && connectionsOffset >= usersPage.__connectionsTotal) {
				usersPage.__connectionsOffset = usersPage.__lastPageOffset(usersPage.__connectionsTotal)
				refreshNeeded = true
			}
			if (refreshNeeded)
				usersPage.updateGui()
		}
		var isCurrent = function() {
			return usersPage && generation === usersPage.__requestGeneration && client === usersPage.apiClient && tenantId === usersPage.tenantId
		}
		var requestsRequest = {"text": usersPage.__text, "offset": requestsOffset, "count": usersPage.__pageSize}
		client.fetchUserConnectionRequests(tenantId, requestsRequest, function(data, errorText) {
			if (!isCurrent())
				return
			if (data) {
				usersPage.__requestsTotal = data.totalCount
				usersPage.__setRequestRows(data.requests)
				usersPage.pendingCountRead(data.totalCount)
			} else {
				usersPage.__requestsTotal = 0
				usersPage.requestRows = []
				if (errorText)
					PopupManager.addErrorMessage(errorText, true)
			}
			finish()
		})
		var connectionsRequest = {"text": usersPage.__text, "offset": connectionsOffset, "count": usersPage.__pageSize}
		client.fetchUserConnections(tenantId, connectionsRequest, function(data, errorText) {
			if (!isCurrent())
				return
			if (data) {
				usersPage.__connectionsTotal = data.totalCount
				usersPage.__setConnectionRows(data.connections)
			} else {
				usersPage.__connectionsTotal = 0
				usersPage.connectionRows = []
				if (errorText)
					PopupManager.addErrorMessage(errorText, true)
			}
			finish()
		})
	}

	function __lastPageOffset(totalCount) {
		return Math.floor(Math.max(0, totalCount - 1) / usersPage.__pageSize) * usersPage.__pageSize
	}

	function __setRequestRows(requests) {
		var rows = []
		for (var i = 0; i < requests.length; i++) {
			var request = requests[i]
			var isInvitation = request.direction === "OrganizationInvites"
			rows.push({"id": request.id,
					   "user": request.userName || "",
					   "kind": isInvitation ? "invitation" : "request",
					   "state": isInvitation ? qsTr("Invited, waiting for the user") : qsTr("Asks to connect"),
					   "message": request.message || "",
					   "since": ContractTexts.dateText(request.createdAt)})
		}
		usersPage.requestRows = rows
	}

	function __setConnectionRows(connections) {
		var rows = []
		for (var i = 0; i < connections.length; i++) {
			var connection = connections[i]
			rows.push({"id": connection.userId,
					   "user": connection.userName || "",
					   "channel": ContractTexts.connectionChannelText(connection.channel),
					   "since": ContractTexts.dateText(connection.connectedAt),
					   "isRemovable": connection.isRemovable === true})
		}
		usersPage.connectionRows = rows
	}

	function __restart() {
		usersPage.__requestGeneration++
		usersPage.__loading = false
		usersPage.__refreshNeeded = false
		usersPage.__requestsOffset = 0
		usersPage.__connectionsOffset = 0
		usersPage.requestRows = []
		usersPage.connectionRows = []
		usersPage.__requestsTotal = 0
		usersPage.__connectionsTotal = 0
		if (usersPage.visible)
			Qt.callLater(usersPage.updateGui)
	}

	onApiClientChanged: usersPage.__restart()
	onTenantIdChanged: usersPage.__restart()

	onVisibleChanged: {
		if (usersPage.visible)
			usersPage.updateGui()
	}

	// The search starts again from the first pages
	function setFilter(text) {
		if (usersPage.__text === text)
			return
		usersPage.__text = text
		usersPage.__requestsOffset = 0
		usersPage.__connectionsOffset = 0
		usersPage.updateGui()
	}

	// Every command reads the lists again after its answer
	function __finish(result, errorText, doneText, failureText) {
		if (!usersPage)
			return
		usersPage.busy = false
		if (!result)
			PopupManager.addErrorMessage(errorText || failureText, true)
		else if (doneText !== "")
			PopupManager.addInfoMessage(doneText, true)
		usersPage.updateGui()
	}

	// The answer does not tell whether a user has the identifier
	function invite(identifier, message) {
		if (!usersPage.apiClient || usersPage.busy || !usersPage.canConnect || identifier.trim() === "")
			return
		usersPage.busy = true
		usersPage.apiClient.inviteUserConnection(usersPage.tenantId, identifier.trim(), message.trim(), function(result, errorText) {
			var doneText = result && result.requestId === "" ? qsTr("An invitation of this user is waiting already") : qsTr("The invitation was sent")
			usersPage.__finish(result, errorText, doneText, qsTr("The invitation was not sent"))
		})
	}

	function answerRequest(requestId, isApproved) {
		if (!usersPage.apiClient || usersPage.busy || !usersPage.canConnect)
			return
		usersPage.busy = true
		usersPage.apiClient.answerUserConnectionRequest(usersPage.tenantId, requestId, isApproved, function(result, errorText) {
			usersPage.__finish(result, errorText, isApproved ? qsTr("The user is connected") : qsTr("The request was declined"),
							   qsTr("The answer was not sent"))
		})
	}

	function cancelInvitation(requestId) {
		if (!usersPage.apiClient || usersPage.busy || !usersPage.canConnect)
			return
		usersPage.busy = true
		usersPage.apiClient.cancelUserConnectionInvitation(usersPage.tenantId, requestId, function(result, errorText) {
			usersPage.__finish(result, errorText, qsTr("The invitation was withdrawn"), qsTr("The invitation was not withdrawn"))
		})
	}

	function removeConnection(userId) {
		if (!usersPage.apiClient || usersPage.busy || !usersPage.canRemove)
			return
		usersPage.busy = true
		usersPage.apiClient.removeUserConnection(usersPage.tenantId, userId, function(result, errorText) {
			usersPage.__finish(result, errorText, qsTr("The connection was removed"), qsTr("The connection was not removed"))
		})
	}

	function __rowOf(rows, rowId) {
		for (var i = 0; i < rows.length; i++) {
			if (rows[i].id === rowId)
				return rows[i]
		}
		return null
	}

	function confirmRemove(userId) {
		var row = usersPage.__rowOf(usersPage.connectionRows, userId)
		if (row && row.isRemovable && usersPage.canRemove)
			ModalDialogManager.openDialog(removeDialogComp, {"userId": userId, "userName": row.user})
	}

	function openInviteDialog() {
		if (usersPage.canConnect)
			ModalDialogManager.openDialog(inviteDialogComp, {})
	}

	// The search waits until the user stops typing
	Timer {
		id: searchTimer
		interval: 400
		onTriggered: {
			usersPage.setFilter(searchInput.text.trim())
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

		BaseText {
			width: parent.width
			wrapMode: Text.WordWrap
			text: qsTr("Users connected to the organization without being its members. You may add them to your contracts with people; a connection gives no access to their data.")
			font.pixelSize: Style.fontSizeM
			color: Style.textColor
		}

		Row {
			spacing: Style.marginM

			CustomTextField {
				id: searchInput
				objectName: "TenantUserConnectionsSearch"
				width: Style.sizeHintXS
				height: Style.controlHeightM
				placeHolderText: qsTr("Search by user")
				onTextChanged: {
					searchTimer.restart()
				}
			}

			Button {
				objectName: "TenantUserConnectionsInviteButton"
				text: qsTr("Invite a user")
				visible: usersPage.canConnect
				enabled: !usersPage.busy && usersPage.apiClient !== null
				onClicked: {
					usersPage.openInviteDialog()
				}
			}
		}

		BaseText {
			objectName: "TenantUserConnectionsRequestsTitle"
			visible: usersPage.__requestsTotal > 0
			text: qsTr("Waiting: %1").arg(usersPage.__requestsTotal)
			font.pixelSize: Style.fontSizeM
			font.bold: true
			color: Style.textColor
		}
	}

	Table {
		id: requestsTable
		objectName: "TenantUserConnectionsRequests"

		anchors.top: headerColumn.bottom
		anchors.topMargin: Style.marginM
		anchors.left: parent.left
		anchors.leftMargin: Style.marginXL
		anchors.right: parent.right
		anchors.rightMargin: Style.marginXL

		// As high as the requests of the page, up to five rows; more are scrolled
		height: usersPage.__requestsTotal > 0
				? requestsTable.headerHeight + Math.max(1, Math.min(usersPage.requestRows.length, 5)) * requestsTable.itemHeight + Style.marginXS : 0
		visible: usersPage.__requestsTotal > 0

		selectable: false
		elements: usersPage.requestRows
	}

	Row {
		id: requestsPageControls
		anchors.top: requestsTable.bottom
		anchors.topMargin: Style.marginS
		anchors.right: parent.right
		anchors.rightMargin: Style.marginXL
		spacing: Style.marginM
		visible: usersPage.__requestsTotal > usersPage.__pageSize
		height: visible ? Style.controlHeightM : 0

		BaseText {
			anchors.verticalCenter: parent.verticalCenter
			text: qsTr("%1–%2 of %3").arg(usersPage.__requestsOffset + 1)
				.arg(Math.min(usersPage.__requestsOffset + usersPage.__pageSize, usersPage.__requestsTotal)).arg(usersPage.__requestsTotal)
			font.pixelSize: Style.fontSizeS
			color: Style.inactiveTextColor
		}
		Button {
			text: qsTr("Previous")
			enabled: !usersPage.__loading && usersPage.__requestsOffset > 0
			onClicked: {
				usersPage.__requestsOffset = Math.max(0, usersPage.__requestsOffset - usersPage.__pageSize)
				usersPage.updateGui()
			}
		}
		Button {
			text: qsTr("Next")
			enabled: !usersPage.__loading && usersPage.__requestsOffset + usersPage.__pageSize < usersPage.__requestsTotal
			onClicked: {
				usersPage.__requestsOffset += usersPage.__pageSize
				usersPage.updateGui()
			}
		}
	}

	// Over the connections only when the requests are shown above them
	BaseText {
		id: connectionsTitle
		objectName: "TenantUserConnectionsConnectionsTitle"
		anchors.top: requestsPageControls.bottom
		anchors.topMargin: visible ? Style.marginL : 0
		anchors.left: parent.left
		anchors.leftMargin: Style.marginXL
		visible: usersPage.__requestsTotal > 0 && usersPage.__connectionsTotal > 0
		height: visible ? implicitHeight : 0
		text: qsTr("Connected: %1").arg(usersPage.__connectionsTotal)
		font.pixelSize: Style.fontSizeM
		font.bold: true
		color: Style.textColor
	}

	Table {
		id: connectionsTable

		anchors.top: connectionsTitle.bottom
		anchors.topMargin: Style.marginM
		anchors.left: parent.left
		anchors.leftMargin: Style.marginXL
		anchors.right: parent.right
		anchors.rightMargin: Style.marginXL
		anchors.bottom: pageControls.visible ? pageControls.top : parent.bottom
		anchors.bottomMargin: Style.marginXL

		selectable: false
		elements: usersPage.connectionRows
	}

	BaseText {
		objectName: "TenantUserConnectionsEmpty"
		anchors.centerIn: connectionsTable
		visible: !usersPage.__loading && usersPage.__connectionsTotal === 0
		text: usersPage.__text !== "" ? qsTr("No connected user matches") : qsTr("No user is connected to the organization")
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
		visible: usersPage.__connectionsTotal > usersPage.__pageSize

		BaseText {
			anchors.verticalCenter: parent.verticalCenter
			text: qsTr("%1–%2 of %3").arg(usersPage.__connectionsOffset + 1)
				.arg(Math.min(usersPage.__connectionsOffset + usersPage.__pageSize, usersPage.__connectionsTotal)).arg(usersPage.__connectionsTotal)
			font.pixelSize: Style.fontSizeS
			color: Style.inactiveTextColor
		}
		Button {
			text: qsTr("Previous")
			enabled: !usersPage.__loading && usersPage.__connectionsOffset > 0
			onClicked: {
				usersPage.__connectionsOffset = Math.max(0, usersPage.__connectionsOffset - usersPage.__pageSize)
				usersPage.updateGui()
			}
		}
		Button {
			text: qsTr("Next")
			enabled: !usersPage.__loading && usersPage.__connectionsOffset + usersPage.__pageSize < usersPage.__connectionsTotal
			onClicked: {
				usersPage.__connectionsOffset += usersPage.__pageSize
				usersPage.updateGui()
			}
		}
	}

	TableHeaders {
		id: requestsHeaders

		Component.onCompleted: {
			addHeader("user", qsTr("User"), false, false)
			addHeader("state", qsTr("State"), false, false)
			addHeader("message", qsTr("Message"), false, false)
			addHeader("since", qsTr("Since"), false, false)
			addHeader("actions", "", false, false)
			requestsTable.setColumnContentById("actions", requestActionsComp)
			requestsTable.headers = requestsHeaders
		}
	}

	TableHeaders {
		id: connectionsHeaders

		Component.onCompleted: {
			addHeader("user", qsTr("User"), false, false)
			addHeader("channel", qsTr("Connected"), false, false)
			addHeader("since", qsTr("Since"), false, false)
			addHeader("actions", "", false, false)
			connectionsTable.setColumnContentById("actions", connectionActionsComp)
			connectionsTable.headers = connectionsHeaders
		}
	}

	Component {
		id: requestActionsComp

		TableCellDelegateBase {
			id: requestActions

			readonly property var rowData: requestActions.getRowData()
			readonly property string requestId: requestActions.rowData ? (requestActions.rowData.id || "") : ""
			readonly property string kind: requestActions.rowData ? (requestActions.rowData.kind || "") : ""

			Row {
				anchors.verticalCenter: parent.verticalCenter
				anchors.right: parent.right
				anchors.rightMargin: Style.marginM
				spacing: Style.marginS
				visible: usersPage.canConnect

				Button {
					variant: "primary"
					text: qsTr("Accept")
					visible: requestActions.kind === "request"
					enabled: !usersPage.busy
					onClicked: {
						usersPage.answerRequest(requestActions.requestId, true)
					}
				}

				Button {
					text: qsTr("Decline")
					visible: requestActions.kind === "request"
					enabled: !usersPage.busy
					onClicked: {
						usersPage.answerRequest(requestActions.requestId, false)
					}
				}

				Button {
					text: qsTr("Withdraw")
					visible: requestActions.kind === "invitation"
					enabled: !usersPage.busy
					onClicked: {
						usersPage.cancelInvitation(requestActions.requestId)
					}
				}
			}
		}
	}

	Component {
		id: connectionActionsComp

		TableCellDelegateBase {
			id: connectionActions

			readonly property var rowData: connectionActions.getRowData()
			readonly property string userId: connectionActions.rowData ? (connectionActions.rowData.id || "") : ""

			Button {
				anchors.verticalCenter: parent.verticalCenter
				anchors.right: parent.right
				anchors.rightMargin: Style.marginM
				text: qsTr("Remove")
				visible: usersPage.canRemove && (connectionActions.rowData ? connectionActions.rowData.isRemovable === true : false)
				enabled: !usersPage.busy
				onClicked: {
					usersPage.confirmRemove(connectionActions.userId)
				}
			}
		}
	}

	Component {
		id: removeDialogComp

		MessageDialog {
			id: removeDialog
			property string userId: ""
			property string userName: ""
			width: Style.sizeHintM
			title: qsTr("Remove the connection")
			message: qsTr("Remove the connection to \"%1\"? The user can no longer be added to new contracts; the contracts in force stay.").arg(removeDialog.userName)
			onFinished: {
				if (buttonId == Enums.yes && removeDialog.userId !== "")
					usersPage.removeConnection(removeDialog.userId)
			}
		}
	}

	// The login or the e-mail of the user, and a message to it
	Component {
		id: inviteDialogComp

		Dialog {
			id: inviteDialog

			width: Math.max(Style.sizeHintM, Math.min(ModalDialogManager.activeView.width - 100, Style.sizeHintXL))
			title: qsTr("Invite a user")

			onStarted: {
				addButton(Enums.ok, qsTr("Send invitation"), false, false, "primary")
				addButton(Enums.cancel, qsTr("Cancel"), true)
			}

			onFinished: {
				if (buttonId == Enums.ok && inviteDialog.contentItem)
					usersPage.invite(inviteDialog.contentItem.identifier, inviteDialog.contentItem.message)
			}

			contentComp: Component {
				Item {
					id: inviteContent

					width: inviteDialog.width
					height: inviteColumn.height + 2 * Style.marginXL

					readonly property string identifier: identifierInput.text.trim()
					readonly property string message: messageInput.text.trim()

					Column {
						id: inviteColumn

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
							text: qsTr("The user gets the invitation among its organizations. You will not learn whether a user has this login or e-mail until it accepts.")
							font.pixelSize: Style.fontSizeS
							color: Style.inactiveTextColor
						}

						GroupElementView {
							width: parent.width

							TextInputElementView {
								id: identifierInput
								objectName: "TenantUserConnectionsIdentifier"
								name: qsTr("Login or e-mail")
								placeHolderText: qsTr("Enter the login or e-mail...")

								onTextChanged: {
									if (inviteDialog.buttons)
										inviteDialog.buttons.setButtonState(Enums.ok, identifierInput.text.trim().length > 0)
								}
							}

							TextInputElementView {
								id: messageInput
								objectName: "TenantUserConnectionsMessage"
								name: qsTr("Message to the user")
								placeHolderText: qsTr("Optional")
							}
						}
					}
				}
			}
		}
	}
}
