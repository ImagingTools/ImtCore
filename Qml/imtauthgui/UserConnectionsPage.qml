// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtauthgui 1.0

/**
 * UserConnectionsPage
 *
 * The connections of users to organizations that are not their members, seen from one of the two sides:
 * - "User": the organizations the signed in user is connected to. It asks one by its connection code, answers the
 *   invitations, withdraws its requests and, with a proposals client, proposes a contract to a connected organization.
 * - "Organization": the users connected to the organization tenantId. It invites one by its login or e-mail, answers
 *   their requests and withdraws its invitations; the stateManager decides who may.
 * A connected organization may add the user to its contracts with people; the connection gives it no access.
 * Both lists are read a page at a time, searched and counted by the server.
 */
Item {
	id: connectionsPage

	anchors.fill: parent

	// The title of the page where no header shows it, as in the personal space
	property string title: ""
	// The content is as wide as the one of the other pages and centered
	readonly property int __sideMargin: Math.max((connectionsPage.width - Math.min(connectionsPage.width - Style.marginXL * 2, Style.contentWidthMax)) / 2, Style.marginXL)

	// "User" or "Organization"
	property string side: "Organization"
	// UserConnectionsApiClient
	property var apiClient: null
	// ContractProposalsApiClient of the side "User"; without it no contract is proposed
	property var proposalsApiClient: null
	// The organization of the side "Organization"
	property string tenantId: ""
	// TenantEditorStateManager of the side "Organization"
	property var stateManager: null

	readonly property bool isUserSide: connectionsPage.side === "User"
	readonly property bool canConnect: connectionsPage.isUserSide ? true : (connectionsPage.stateManager ? connectionsPage.stateManager.canConnectOrganization : false)
	// The user connects by the code of an organization, the organization invites a user
	readonly property bool canAdd: connectionsPage.canConnect && (!connectionsPage.isUserSide || AuthorizationController.connectionCodesEnabled)
	readonly property bool canRemove: connectionsPage.isUserSide ? true : (connectionsPage.stateManager ? connectionsPage.stateManager.canRemoveOrganizationConnection : false)
	readonly property bool canPropose: connectionsPage.isUserSide && connectionsPage.proposalsApiClient !== null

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

	// A command of the page changed the requests or the connections: the badges count again
	signal commandSucceeded()

	// Both lists are read together; a second reading waits for the first
	function updateGui() {
		if (!connectionsPage.apiClient || (!connectionsPage.isUserSide && connectionsPage.tenantId === ""))
			return
		if (connectionsPage.__loading) {
			connectionsPage.__refreshNeeded = true
			return
		}
		connectionsPage.__loading = true
		var generation = ++connectionsPage.__requestGeneration
		var client = connectionsPage.apiClient
		var tenantId = connectionsPage.tenantId
		var requestsOffset = connectionsPage.__requestsOffset
		var connectionsOffset = connectionsPage.__connectionsOffset
		var answers = 0
		var finish = function() {
			answers++
			if (answers < 2)
				return
			connectionsPage.__loading = false
			var refreshNeeded = connectionsPage.__refreshNeeded
			connectionsPage.__refreshNeeded = false
			// A page is past the end after a change: the last page is read
			if (requestsOffset > 0 && requestsOffset >= connectionsPage.__requestsTotal) {
				connectionsPage.__requestsOffset = connectionsPage.__lastPageOffset(connectionsPage.__requestsTotal)
				refreshNeeded = true
			}
			if (connectionsOffset > 0 && connectionsOffset >= connectionsPage.__connectionsTotal) {
				connectionsPage.__connectionsOffset = connectionsPage.__lastPageOffset(connectionsPage.__connectionsTotal)
				refreshNeeded = true
			}
			if (refreshNeeded)
				connectionsPage.updateGui()
		}
		var isCurrent = function() {
			return connectionsPage && generation === connectionsPage.__requestGeneration && client === connectionsPage.apiClient && tenantId === connectionsPage.tenantId
		}
		var requestsCallback = function(data, errorText) {
			if (!isCurrent())
				return
			if (data) {
				connectionsPage.__requestsTotal = data.totalCount
				connectionsPage.__setRequestRows(data.requests)
			} else {
				connectionsPage.__requestsTotal = 0
				connectionsPage.requestRows = []
				if (errorText)
					PopupManager.addErrorMessage(errorText, true)
			}
			finish()
		}
		var connectionsCallback = function(data, errorText) {
			if (!isCurrent())
				return
			if (data) {
				connectionsPage.__connectionsTotal = data.totalCount
				connectionsPage.__setConnectionRows(data.connections)
			} else {
				connectionsPage.__connectionsTotal = 0
				connectionsPage.connectionRows = []
				if (errorText)
					PopupManager.addErrorMessage(errorText, true)
			}
			finish()
		}
		var requestsRequest = {"text": connectionsPage.__text, "offset": requestsOffset, "count": connectionsPage.__pageSize}
		var connectionsRequest = {"text": connectionsPage.__text, "offset": connectionsOffset, "count": connectionsPage.__pageSize}
		if (connectionsPage.isUserSide) {
			client.fetchMyConnectionRequests(requestsRequest, requestsCallback)
			client.fetchMyConnections(connectionsRequest, connectionsCallback)
		} else {
			client.fetchUserConnectionRequests(tenantId, requestsRequest, requestsCallback)
			client.fetchUserConnections(tenantId, connectionsRequest, connectionsCallback)
		}
	}

	function __lastPageOffset(totalCount) {
		return Math.floor(Math.max(0, totalCount - 1) / connectionsPage.__pageSize) * connectionsPage.__pageSize
	}

	// A request waits for the answer of this side, or of the other side
	function __setRequestRows(requests) {
		var rows = []
		for (var i = 0; i < requests.length; i++) {
			var request = requests[i]
			var isInvitation = request.direction === "OrganizationInvites"
			var toAnswer = connectionsPage.isUserSide ? isInvitation : !isInvitation
			var state = ""
			if (connectionsPage.isUserSide)
				state = isInvitation ? qsTr("Invites you") : qsTr("Waiting for the organization")
			else
				state = isInvitation ? qsTr("Invited, waiting for the user") : qsTr("Asks to connect")
			rows.push({"id": request.id,
					   "organization": request.tenantName || "",
					   "user": request.userName || "",
					   "toAnswer": toAnswer,
					   "state": state,
					   "message": request.message || "",
					   "since": ContractTexts.dateText(request.createdAt)})
		}
		connectionsPage.requestRows = rows
	}

	// The row is the organization for the user and the user for the organization
	function __setConnectionRows(connections) {
		var rows = []
		for (var i = 0; i < connections.length; i++) {
			var connection = connections[i]
			rows.push({"id": connectionsPage.isUserSide ? connection.tenantId : connection.userId,
					   "organization": connection.tenantName || "",
					   "user": connection.userName || "",
					   "channel": ContractTexts.connectionChannelText(connection.channel),
					   "since": ContractTexts.dateText(connection.connectedAt),
					   "isRemovable": connection.isRemovable === true})
		}
		connectionsPage.connectionRows = rows
	}

	function __restart() {
		connectionsPage.__requestGeneration++
		connectionsPage.__loading = false
		connectionsPage.__refreshNeeded = false
		connectionsPage.__requestsOffset = 0
		connectionsPage.__connectionsOffset = 0
		connectionsPage.requestRows = []
		connectionsPage.connectionRows = []
		connectionsPage.__requestsTotal = 0
		connectionsPage.__connectionsTotal = 0
		if (connectionsPage.visible)
			Qt.callLater(connectionsPage.updateGui)
	}

	onApiClientChanged: connectionsPage.__restart()
	onTenantIdChanged: connectionsPage.__restart()
	onSideChanged: {
		connectionsPage.__setHeaders()
		connectionsPage.__restart()
	}

	// Deferred like the restart, so a page made and shown in one round reads once
	onVisibleChanged: {
		if (connectionsPage.visible)
			Qt.callLater(connectionsPage.updateGui)
	}

	// A request, an answer or a removal of the other side is read at once
	function __onNotificationsReceived(items) {
		var subjectTypeId = connectionsPage.isUserSide ? "MyConnection" : "UserConnectionRequest"
		for (var i = 0; i < items.length; i++) {
			if (items[i].subjectTypeId === subjectTypeId) {
				if (connectionsPage.visible)
					Qt.callLater(connectionsPage.updateGui)
				return
			}
		}
	}

	Component.onCompleted: Events.subscribeEvent("NotificationsReceived", connectionsPage.__onNotificationsReceived)
	Component.onDestruction: Events.unSubscribeEvent("NotificationsReceived", connectionsPage.__onNotificationsReceived)

	// The search starts again from the first pages
	function setFilter(text) {
		if (connectionsPage.__text === text)
			return
		connectionsPage.__text = text
		connectionsPage.__requestsOffset = 0
		connectionsPage.__connectionsOffset = 0
		connectionsPage.updateGui()
	}

	// Every command reads the lists again after its answer
	function __finish(result, errorText, doneText, failureText) {
		if (!connectionsPage)
			return
		connectionsPage.busy = false
		if (!result)
			PopupManager.addErrorMessage(errorText || failureText, true)
		else if (doneText !== "")
			PopupManager.addInfoMessage(doneText, true)
		connectionsPage.updateGui()
		if (result)
			connectionsPage.commandSucceeded()
	}

	// The user asks an organization by its connection code
	function requestConnection(code, message) {
		if (!connectionsPage.apiClient || connectionsPage.busy || !connectionsPage.isUserSide || code.trim() === "")
			return
		connectionsPage.busy = true
		connectionsPage.apiClient.requestConnection(code.trim(), "", message.trim(), function(result, errorText) {
			connectionsPage.__finish(result, errorText, qsTr("The request was sent to the organization"), qsTr("The request was not sent"))
		})
	}

	// The organization invites a user; the answer does not tell whether a user has the identifier
	function invite(identifier, message) {
		if (!connectionsPage.apiClient || connectionsPage.busy || connectionsPage.isUserSide || !connectionsPage.canConnect || identifier.trim() === "")
			return
		connectionsPage.busy = true
		connectionsPage.apiClient.inviteUserConnection(connectionsPage.tenantId, identifier.trim(), message.trim(), function(result, errorText) {
			var doneText = result && result.requestId === "" ? qsTr("An invitation of this user is waiting already") : qsTr("The invitation was sent")
			connectionsPage.__finish(result, errorText, doneText, qsTr("The invitation was not sent"))
		})
	}

	// The user answers an invitation, the organization a request
	function answer(requestId, isAccepted) {
		if (!connectionsPage.apiClient || connectionsPage.busy || !connectionsPage.canConnect)
			return
		connectionsPage.busy = true
		var failureText = qsTr("The answer was not sent")
		if (connectionsPage.isUserSide) {
			connectionsPage.apiClient.answerConnectionInvitation(requestId, isAccepted, function(result, errorText) {
				connectionsPage.__finish(result, errorText, isAccepted ? qsTr("You are connected to the organization") : qsTr("The invitation was declined"), failureText)
			})
		} else {
			connectionsPage.apiClient.answerUserConnectionRequest(connectionsPage.tenantId, requestId, isAccepted, function(result, errorText) {
				connectionsPage.__finish(result, errorText, isAccepted ? qsTr("The user is connected") : qsTr("The request was declined"), failureText)
			})
		}
	}

	// The user withdraws its request, the organization its invitation
	function withdraw(requestId) {
		if (!connectionsPage.apiClient || connectionsPage.busy || !connectionsPage.canConnect)
			return
		connectionsPage.busy = true
		if (connectionsPage.isUserSide) {
			connectionsPage.apiClient.cancelMyConnectionRequest(requestId, function(result, errorText) {
				connectionsPage.__finish(result, errorText, qsTr("The request was withdrawn"), qsTr("The request was not withdrawn"))
			})
		} else {
			connectionsPage.apiClient.cancelUserConnectionInvitation(connectionsPage.tenantId, requestId, function(result, errorText) {
				connectionsPage.__finish(result, errorText, qsTr("The invitation was withdrawn"), qsTr("The invitation was not withdrawn"))
			})
		}
	}

	// The organization of the user, or the user of the organization
	function removeConnection(connectionId) {
		if (!connectionsPage.apiClient || connectionsPage.busy || !connectionsPage.canRemove)
			return
		connectionsPage.busy = true
		var callback = function(result, errorText) {
			connectionsPage.__finish(result, errorText, qsTr("The connection was removed"), qsTr("The connection was not removed"))
		}
		if (connectionsPage.isUserSide)
			connectionsPage.apiClient.removeMyConnection(connectionId, callback)
		else
			connectionsPage.apiClient.removeUserConnection(connectionsPage.tenantId, connectionId, callback)
	}

	// The last proposal the server refused: offered again, so it is not typed twice
	property var __refusedProposal: null

	function proposeContract(tenantId, name, terms, message) {
		if (!connectionsPage.canPropose || connectionsPage.busy || tenantId === "" || name.trim() === "")
			return
		connectionsPage.busy = true
		connectionsPage.proposalsApiClient.proposeContract(tenantId, name.trim(), terms, message.trim(), function(result, errorText) {
			if (!connectionsPage)
				return
			connectionsPage.busy = false
			connectionsPage.__refusedProposal = result ? null : {"tenantId": tenantId, "name": name, "terms": terms, "message": message}
			if (!result)
				PopupManager.addErrorMessage(errorText || qsTr("The proposal was not sent"), true)
			else
				PopupManager.addInfoMessage(qsTr("The proposal was sent to the organization"), true)
		})
	}

	function openProposeDialog(tenantId) {
		var row = connectionsPage.__rowOf(connectionsPage.connectionRows, tenantId)
		if (row && connectionsPage.canPropose)
			ModalDialogManager.openDialog(proposeDialogComp, {"tenantId": tenantId, "organizationName": row.organization})
	}

	function __rowOf(rows, rowId) {
		for (var i = 0; i < rows.length; i++) {
			if (rows[i].id === rowId)
				return rows[i]
		}
		return null
	}

	function confirmRemove(connectionId) {
		var row = connectionsPage.__rowOf(connectionsPage.connectionRows, connectionId)
		if (row && row.isRemovable && connectionsPage.canRemove)
			ModalDialogManager.openDialog(removeDialogComp, {"connectionId": connectionId, "partyName": connectionsPage.isUserSide ? row.organization : row.user})
	}

	// The user connects by a code, the organization invites a user
	function openAddDialog() {
		if (connectionsPage.canAdd)
			ModalDialogManager.openDialog(connectionsPage.isUserSide ? connectDialogComp : inviteDialogComp, {})
	}

	// The search waits until the user stops typing
	Timer {
		id: searchTimer
		interval: 400
		onTriggered: {
			connectionsPage.setFilter(searchInput.text.trim())
		}
	}

	Column {
		id: headerColumn

		anchors.top: parent.top
		anchors.topMargin: Style.marginXL
		anchors.left: parent.left
		anchors.leftMargin: connectionsPage.__sideMargin
		anchors.right: parent.right
		anchors.rightMargin: connectionsPage.__sideMargin

		spacing: Style.marginM

		BaseText {
			objectName: "PageTitle"
			visible: connectionsPage.title !== ""
			text: connectionsPage.title
			font.pixelSize: Style.fontSizeXL
			font.bold: true
			color: Style.textColor
		}

		BaseText {
			objectName: "ConnectionsSummary"
			width: parent.width
			wrapMode: Text.WordWrap
			text: connectionsPage.isUserSide
				  ? qsTr("Organizations you are connected to without being their member. They may offer you their contracts; a connection gives them no access to your data. The organizations you work in are in the list of the spaces.")
				  : qsTr("Users the organization created and users connected to it by a request or an invitation. You may add them to your contracts with people; a connection gives no access to their data.")
			font.pixelSize: Style.fontSizeM
			color: Style.inactiveTextColor
		}

		Row {
			spacing: Style.marginM

			CustomTextField {
				id: searchInput
				objectName: "ConnectionsSearch"
				width: Style.sizeHintXS
				height: Style.controlHeightM
				placeHolderText: connectionsPage.isUserSide ? qsTr("Search by organization") : qsTr("Search by user")
				onTextChanged: {
					searchTimer.restart()
				}
			}

			Button {
				objectName: "ConnectionsAddButton"
				text: connectionsPage.isUserSide ? qsTr("Connect to an organization") : qsTr("Invite a user")
				visible: connectionsPage.canAdd
				enabled: !connectionsPage.busy && connectionsPage.apiClient !== null
				onClicked: {
					connectionsPage.openAddDialog()
				}
			}
		}

		BaseText {
			objectName: "ConnectionsRequestsTitle"
			visible: connectionsPage.__requestsTotal > 0
			text: qsTr("Waiting: %1").arg(connectionsPage.__requestsTotal)
			font.pixelSize: Style.fontSizeM
			font.bold: true
			color: Style.textColor
		}
	}

	Table {
		id: requestsTable
		objectName: "ConnectionsRequests"

		anchors.top: headerColumn.bottom
		anchors.topMargin: Style.marginM
		anchors.left: parent.left
		anchors.leftMargin: connectionsPage.__sideMargin
		anchors.right: parent.right
		anchors.rightMargin: connectionsPage.__sideMargin

		// As high as the requests of the page, up to five rows; more are scrolled
		height: connectionsPage.__requestsTotal > 0
				? requestsTable.headerHeight + Math.max(1, Math.min(connectionsPage.requestRows.length, 5)) * requestsTable.itemHeight + Style.marginXS : 0
		visible: connectionsPage.__requestsTotal > 0

		selectable: false
		elements: connectionsPage.requestRows
	}

	Row {
		id: requestsPageControls
		anchors.top: requestsTable.bottom
		anchors.topMargin: Style.marginS
		anchors.right: parent.right
		anchors.rightMargin: connectionsPage.__sideMargin
		spacing: Style.marginM
		visible: connectionsPage.__requestsTotal > connectionsPage.__pageSize
		height: visible ? Style.controlHeightM : 0

		BaseText {
			anchors.verticalCenter: parent.verticalCenter
			text: qsTr("%1–%2 of %3").arg(connectionsPage.__requestsOffset + 1)
				.arg(Math.min(connectionsPage.__requestsOffset + connectionsPage.__pageSize, connectionsPage.__requestsTotal)).arg(connectionsPage.__requestsTotal)
			font.pixelSize: Style.fontSizeS
			color: Style.inactiveTextColor
		}
		Button {
			text: qsTr("Previous")
			enabled: !connectionsPage.__loading && connectionsPage.__requestsOffset > 0
			onClicked: {
				connectionsPage.__requestsOffset = Math.max(0, connectionsPage.__requestsOffset - connectionsPage.__pageSize)
				connectionsPage.updateGui()
			}
		}
		Button {
			text: qsTr("Next")
			enabled: !connectionsPage.__loading && connectionsPage.__requestsOffset + connectionsPage.__pageSize < connectionsPage.__requestsTotal
			onClicked: {
				connectionsPage.__requestsOffset += connectionsPage.__pageSize
				connectionsPage.updateGui()
			}
		}
	}

	// Over the connections only when the requests are shown above them
	BaseText {
		id: connectionsTitle
		objectName: "ConnectionsConnectionsTitle"
		anchors.top: requestsPageControls.bottom
		anchors.topMargin: visible ? Style.marginL : 0
		anchors.left: parent.left
		anchors.leftMargin: connectionsPage.__sideMargin
		visible: connectionsPage.__requestsTotal > 0 && connectionsPage.__connectionsTotal > 0
		height: visible ? implicitHeight : 0
		text: qsTr("Connected: %1").arg(connectionsPage.__connectionsTotal)
		font.pixelSize: Style.fontSizeM
		font.bold: true
		color: Style.textColor
	}

	Table {
		id: connectionsTable

		anchors.top: connectionsTitle.bottom
		anchors.topMargin: Style.marginM
		anchors.left: parent.left
		anchors.leftMargin: connectionsPage.__sideMargin
		anchors.right: parent.right
		anchors.rightMargin: connectionsPage.__sideMargin
		anchors.bottom: pageControls.visible ? pageControls.top : parent.bottom
		anchors.bottomMargin: Style.marginXL

		selectable: false
		elements: connectionsPage.connectionRows
	}

	BaseText {
		objectName: "ConnectionsEmpty"
		anchors.centerIn: connectionsTable
		visible: !connectionsPage.__loading && connectionsPage.__connectionsTotal === 0
		text: connectionsPage.__text !== ""
			  ? (connectionsPage.isUserSide ? qsTr("No organization matches") : qsTr("No connected user matches"))
			  : (connectionsPage.isUserSide ? qsTr("No organization is connected to you") : qsTr("No user is connected to the organization"))
		font.pixelSize: Style.fontSizeM
		color: Style.inactiveTextColor
	}

	Row {
		id: pageControls
		anchors.right: parent.right
		anchors.rightMargin: connectionsPage.__sideMargin
		anchors.bottom: parent.bottom
		anchors.bottomMargin: Style.marginL
		spacing: Style.marginM
		visible: connectionsPage.__connectionsTotal > connectionsPage.__pageSize

		BaseText {
			anchors.verticalCenter: parent.verticalCenter
			text: qsTr("%1–%2 of %3").arg(connectionsPage.__connectionsOffset + 1)
				.arg(Math.min(connectionsPage.__connectionsOffset + connectionsPage.__pageSize, connectionsPage.__connectionsTotal)).arg(connectionsPage.__connectionsTotal)
			font.pixelSize: Style.fontSizeS
			color: Style.inactiveTextColor
		}
		Button {
			text: qsTr("Previous")
			enabled: !connectionsPage.__loading && connectionsPage.__connectionsOffset > 0
			onClicked: {
				connectionsPage.__connectionsOffset = Math.max(0, connectionsPage.__connectionsOffset - connectionsPage.__pageSize)
				connectionsPage.updateGui()
			}
		}
		Button {
			text: qsTr("Next")
			enabled: !connectionsPage.__loading && connectionsPage.__connectionsOffset + connectionsPage.__pageSize < connectionsPage.__connectionsTotal
			onClicked: {
				connectionsPage.__connectionsOffset += connectionsPage.__pageSize
				connectionsPage.updateGui()
			}
		}
	}

	TableHeaders {
		id: requestsHeaders

		Component.onCompleted: {
			connectionsPage.__setHeaders()
		}
	}

	TableHeaders {
		id: connectionsHeaders
	}

	// The other party of the connection names the rows
	function __setHeaders() {
		var partyId = connectionsPage.isUserSide ? "organization" : "user"
		var partyName = connectionsPage.isUserSide ? qsTr("Organization") : qsTr("User")

		requestsHeaders.clear()
		requestsHeaders.addHeader(partyId, partyName, false, false)
		requestsHeaders.addHeader("state", qsTr("State"), false, false)
		requestsHeaders.addHeader("message", qsTr("Message"), false, false)
		requestsHeaders.addHeader("since", qsTr("Since"), false, false)
		requestsHeaders.addHeader("actions", "", false, false)
		requestsTable.setColumnContentById("actions", requestActionsComp)
		requestsTable.headers = requestsHeaders
		requestsTable.setColumnWidthPercent(partyId, 20)
		requestsTable.setColumnWidthPercent("state", 28)
		requestsTable.setColumnWidthPercent("message", 20)
		requestsTable.setColumnWidthPercent("since", 12)

		connectionsHeaders.clear()
		connectionsHeaders.addHeader(partyId, partyName, false, false)
		connectionsHeaders.addHeader("channel", qsTr("Connected"), false, false)
		connectionsHeaders.addHeader("since", qsTr("Since"), false, false)
		connectionsHeaders.addHeader("actions", "", false, false)
		connectionsTable.setColumnContentById("actions", connectionActionsComp)
		connectionsTable.headers = connectionsHeaders
		connectionsTable.setColumnWidthPercent(partyId, 28)
		connectionsTable.setColumnWidthPercent("channel", 30)
		connectionsTable.setColumnWidthPercent("since", 15)
	}

	Component {
		id: requestActionsComp

		TableCellDelegateBase {
			id: requestActions

			readonly property var rowData: requestActions.getRowData()
			readonly property string requestId: requestActions.rowData ? (requestActions.rowData.id || "") : ""
			readonly property bool toAnswer: requestActions.rowData ? requestActions.rowData.toAnswer === true : false

			Row {
				anchors.verticalCenter: parent.verticalCenter
				anchors.right: parent.right
				anchors.rightMargin: Style.marginM
				spacing: Style.marginS
				visible: connectionsPage.canConnect

				Button {
					variant: "primary"
					text: qsTr("Accept")
					visible: requestActions.toAnswer
					enabled: !connectionsPage.busy
					onClicked: {
						connectionsPage.answer(requestActions.requestId, true)
					}
				}

				Button {
					text: qsTr("Decline")
					visible: requestActions.toAnswer
					enabled: !connectionsPage.busy
					onClicked: {
						connectionsPage.answer(requestActions.requestId, false)
					}
				}

				Button {
					text: qsTr("Withdraw")
					visible: !requestActions.toAnswer
					enabled: !connectionsPage.busy
					onClicked: {
						connectionsPage.withdraw(requestActions.requestId)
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
			readonly property string connectionId: connectionActions.rowData ? (connectionActions.rowData.id || "") : ""

			Row {
				anchors.verticalCenter: parent.verticalCenter
				anchors.right: parent.right
				anchors.rightMargin: Style.marginM
				spacing: Style.marginS

				Button {
					text: qsTr("Propose a contract")
					visible: connectionsPage.canPropose
					enabled: !connectionsPage.busy
					onClicked: {
						connectionsPage.openProposeDialog(connectionActions.connectionId)
					}
				}

				Button {
					text: qsTr("Remove")
					visible: connectionsPage.canRemove && (connectionActions.rowData ? connectionActions.rowData.isRemovable === true : false)
					enabled: !connectionsPage.busy
					onClicked: {
						connectionsPage.confirmRemove(connectionActions.connectionId)
					}
				}
			}
		}
	}

	Component {
		id: removeDialogComp

		MessageDialog {
			id: removeDialog
			property string connectionId: ""
			property string partyName: ""
			width: Style.sizeHintM
			title: qsTr("Remove the connection")
			message: connectionsPage.isUserSide
					 ? qsTr("Remove the connection to \"%1\"? It will not offer you new contracts; the contracts you have stay in force.").arg(removeDialog.partyName)
					 : qsTr("Remove the connection to \"%1\"? The user can no longer be added to new contracts; the contracts in force stay.").arg(removeDialog.partyName)
			onFinished: {
				if (buttonId == Enums.yes && removeDialog.connectionId !== "")
					connectionsPage.removeConnection(removeDialog.connectionId)
			}
		}
	}

	// The code the organization gave, and a message to it
	Component {
		id: connectDialogComp

		Dialog {
			id: connectDialog

			width: Math.max(Style.sizeHintM, Math.min(ModalDialogManager.activeView.width - 2 * Style.marginXXL, Style.sizeHintXL))
			title: qsTr("Connect to an organization")

			onStarted: {
				addButton(Enums.ok, qsTr("Send request"), false, false, "primary")
				addButton(Enums.cancel, qsTr("Cancel"), true)
			}

			onFinished: {
				if (buttonId == Enums.ok && connectDialog.contentItem)
					connectionsPage.requestConnection(connectDialog.contentItem.code, connectDialog.contentItem.message)
			}

			contentComp: Component {
				Item {
					id: connectContent

					width: connectDialog.width
					height: connectColumn.height + 2 * Style.marginXL

					readonly property string code: codeInput.text.trim()
					readonly property string message: connectMessageInput.text.trim()

					Column {
						id: connectColumn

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
							text: qsTr("Enter the connection code the organization gave you. Once it accepts, it may offer you its contracts.")
							font.pixelSize: Style.fontSizeS
							color: Style.inactiveTextColor
						}

						GroupElementView {
							width: parent.width

							TextInputElementView {
								id: codeInput
								objectName: "ConnectionsCode"
								isRequired: true
								name: qsTr("Connection code")
								placeHolderText: qsTr("Enter code...")

								onTextChanged: {
									if (connectDialog.buttons)
										connectDialog.buttons.setButtonState(Enums.ok, codeInput.text.trim().length > 0)
								}
							}

							TextInputElementView {
								id: connectMessageInput
								objectName: "ConnectionsMessage"
								name: qsTr("Message to the organization")
								placeHolderText: qsTr("Optional")
							}
						}
					}
				}
			}
		}
	}

	// The login or the e-mail of the user, and a message to it
	Component {
		id: inviteDialogComp

		Dialog {
			id: inviteDialog

			width: Math.max(Style.sizeHintM, Math.min(ModalDialogManager.activeView.width - 2 * Style.marginXXL, Style.sizeHintXL))
			title: qsTr("Invite a user")

			onStarted: {
				addButton(Enums.ok, qsTr("Send invitation"), false, false, "primary")
				addButton(Enums.cancel, qsTr("Cancel"), true)
			}

			onFinished: {
				if (buttonId == Enums.ok && inviteDialog.contentItem)
					connectionsPage.invite(inviteDialog.contentItem.identifier, inviteDialog.contentItem.message)
			}

			contentComp: Component {
				Item {
					id: inviteContent

					width: inviteDialog.width
					height: inviteColumn.height + 2 * Style.marginXL

					readonly property string identifier: identifierInput.text.trim()
					readonly property string message: inviteMessageInput.text.trim()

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
								objectName: "ConnectionsIdentifier"
								isRequired: true
								name: qsTr("Login or e-mail")
								placeHolderText: qsTr("Enter the login or e-mail...")

								onTextChanged: {
									if (inviteDialog.buttons)
										inviteDialog.buttons.setButtonState(Enums.ok, identifierInput.text.trim().length > 0)
								}
							}

							TextInputElementView {
								id: inviteMessageInput
								objectName: "ConnectionsInviteMessage"
								name: qsTr("Message to the user")
								placeHolderText: qsTr("Optional")
							}
						}
					}
				}
			}
		}
	}

	// The contract the user proposes to a connected organization, with its terms and a message
	Component {
		id: proposeDialogComp

		Dialog {
			id: proposeDialog

			property string tenantId: ""
			property string organizationName: ""

			width: Math.max(Style.sizeHintM, Math.min(ModalDialogManager.activeView.width - 2 * Style.marginXXL, Style.sizeHintXL))
			title: qsTr("Propose a contract to \"%1\"").arg(proposeDialog.organizationName)

			onStarted: {
				addButton(Enums.ok, qsTr("Send proposal"), false, false, "primary")
				addButton(Enums.cancel, qsTr("Cancel"), true)
				if (proposeDialog.buttons)
					proposeDialog.buttons.setButtonState(Enums.ok, false)
				var refused = connectionsPage.__refusedProposal
				if (refused && refused.tenantId === proposeDialog.tenantId)
					proposeDialog.contentItem.setTexts(refused.name, refused.terms, refused.message)
			}

			onFinished: {
				if (buttonId == Enums.ok && proposeDialog.contentItem)
					connectionsPage.proposeContract(proposeDialog.tenantId, proposeDialog.contentItem.name, proposeDialog.contentItem.terms,
													proposeDialog.contentItem.message)
			}

			contentComp: Component {
				Item {
					id: proposeContent

					width: proposeDialog.width
					height: proposeColumn.height + 2 * Style.marginXL

					readonly property string name: proposalNameInput.text.trim()
					readonly property string terms: proposalTermsElement.controlItem ? proposalTermsElement.controlItem.text : ""
					readonly property string message: proposalMessageInput.text.trim()

					function setTexts(name, terms, message) {
						proposalNameInput.text = name
						proposalMessageInput.text = message
						if (proposalTermsElement.controlItem)
							proposalTermsElement.controlItem.text = terms
					}

					Column {
						id: proposeColumn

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
							text: qsTr("The organization decides on your proposal. If it accepts, it prepares the contract, may change it and signs it; then you answer it among your contracts.")
							font.pixelSize: Style.fontSizeS
							color: Style.inactiveTextColor
						}

						GroupElementView {
							width: parent.width

							TextInputElementView {
								id: proposalNameInput
								objectName: "ProposeName"
								isRequired: true
								name: qsTr("Name of the contract")
								placeHolderText: qsTr("Enter name...")

								onTextChanged: {
									if (proposeDialog.buttons)
										proposeDialog.buttons.setButtonState(Enums.ok, proposalNameInput.text.trim().length > 0)
								}
							}

							TextInputElementView {
								id: proposalMessageInput
								objectName: "ProposeMessage"
								name: qsTr("Message to the organization")
								placeHolderText: qsTr("Optional")
							}

							// The terms run over several lines: the field takes the whole row, under its name
							ElementView {
								id: proposalTermsElement
								name: qsTr("Terms")
								controlWidth: proposalTermsElement.contentWidth
								controlComp: Component {
									TextEditCustom {
										objectName: "ProposeTerms"
										width: proposalTermsElement.fittedControlWidth
										height: 6 * Style.controlHeightS
										isDinamicHeight: false
										placeHolderText: qsTr("What you propose")
									}
								}
							}
						}
					}
				}
			}
		}
	}
}
