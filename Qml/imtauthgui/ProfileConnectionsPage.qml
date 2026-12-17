// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtauthgui 1.0

/**
 * ProfileConnectionsPage
 *
 * Organizations tab of the ProfileView: the organizations the signed in user is connected to, from wherever it works.
 * A connected organization may add the user to its contracts with people; the connection gives it no access.
 * The user asks an organization by its connection code, answers the invitations of the organizations and withdraws
 * its own requests. Both lists are read a page at a time, searched and counted by the server.
 * With a proposals client the user proposes a contract to a connected organization.
 */
Item {
	id: connectionsPage

	anchors.fill: parent

	// UserConnectionsApiClient
	property var apiClient: null
	// ContractProposalsApiClient; without it no contract is proposed
	property var proposalsApiClient: null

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

	// After every read: the count of the invitations and requests waiting; the badge counts the invitations itself
	signal pendingCountRead(int count)

	// Both lists are read together; a second reading waits for the first
	function updateGui() {
		if (!connectionsPage.apiClient)
			return
		if (connectionsPage.__loading) {
			connectionsPage.__refreshNeeded = true
			return
		}
		connectionsPage.__loading = true
		var generation = ++connectionsPage.__requestGeneration
		var client = connectionsPage.apiClient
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
		client.fetchMyConnectionRequests({"offset": requestsOffset, "count": connectionsPage.__pageSize}, function(data, errorText) {
			if (!connectionsPage || generation !== connectionsPage.__requestGeneration || client !== connectionsPage.apiClient)
				return
			if (data) {
				connectionsPage.__requestsTotal = data.totalCount
				connectionsPage.__setRequestRows(data.requests)
				connectionsPage.pendingCountRead(data.totalCount)
			} else {
				connectionsPage.__requestsTotal = 0
				connectionsPage.requestRows = []
				if (errorText)
					PopupManager.addErrorMessage(errorText, true)
			}
			finish()
		})
		var request = {"text": connectionsPage.__text, "offset": connectionsOffset, "count": connectionsPage.__pageSize}
		client.fetchMyConnections(request, function(data, errorText) {
			if (!connectionsPage || generation !== connectionsPage.__requestGeneration || client !== connectionsPage.apiClient)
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
		})
	}

	function __lastPageOffset(totalCount) {
		return Math.floor(Math.max(0, totalCount - 1) / connectionsPage.__pageSize) * connectionsPage.__pageSize
	}

	function __setRequestRows(requests) {
		var rows = []
		for (var i = 0; i < requests.length; i++) {
			var request = requests[i]
			var isInvitation = request.direction === "OrganizationInvites"
			rows.push({"id": request.id,
					   "organization": request.tenantName || "",
					   "kind": isInvitation ? "invitation" : "request",
					   "state": isInvitation ? qsTr("Invites you") : qsTr("Waiting for the organization"),
					   "message": request.message || "",
					   "since": ContractTexts.dateText(request.createdAt)})
		}
		connectionsPage.requestRows = rows
	}

	function __setConnectionRows(connections) {
		var rows = []
		for (var i = 0; i < connections.length; i++) {
			var connection = connections[i]
			rows.push({"id": connection.tenantId,
					   "organization": connection.tenantName || "",
					   "channel": ContractTexts.connectionChannelText(connection.channel),
					   "since": ContractTexts.dateText(connection.connectedAt),
					   "isRemovable": connection.isRemovable === true})
		}
		connectionsPage.connectionRows = rows
	}

	onApiClientChanged: {
		connectionsPage.__requestGeneration++
		connectionsPage.__loading = false
		connectionsPage.__refreshNeeded = false
		connectionsPage.__requestsOffset = 0
		connectionsPage.__connectionsOffset = 0
		if (connectionsPage.visible)
			Qt.callLater(connectionsPage.updateGui)
	}

	onVisibleChanged: {
		if (connectionsPage.visible)
			connectionsPage.updateGui()
	}

	// The search starts again from the first page
	function setFilter(text) {
		if (connectionsPage.__text === text)
			return
		connectionsPage.__text = text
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
	}

	function requestConnection(code, message) {
		if (!connectionsPage.apiClient || connectionsPage.busy || code.trim() === "")
			return
		connectionsPage.busy = true
		connectionsPage.apiClient.requestConnection(code.trim(), "", message.trim(), function(result, errorText) {
			connectionsPage.__finish(result, errorText, qsTr("The request was sent to the organization"), qsTr("The request was not sent"))
		})
	}

	function answerInvitation(requestId, isAccepted) {
		if (!connectionsPage.apiClient || connectionsPage.busy)
			return
		connectionsPage.busy = true
		connectionsPage.apiClient.answerConnectionInvitation(requestId, isAccepted, function(result, errorText) {
			connectionsPage.__finish(result, errorText, isAccepted ? qsTr("You are connected to the organization") : qsTr("The invitation was declined"),
									 qsTr("The answer was not sent"))
		})
	}

	function cancelRequest(requestId) {
		if (!connectionsPage.apiClient || connectionsPage.busy)
			return
		connectionsPage.busy = true
		connectionsPage.apiClient.cancelMyConnectionRequest(requestId, function(result, errorText) {
			connectionsPage.__finish(result, errorText, qsTr("The request was withdrawn"), qsTr("The request was not withdrawn"))
		})
	}

	function removeConnection(tenantId) {
		if (!connectionsPage.apiClient || connectionsPage.busy)
			return
		connectionsPage.busy = true
		connectionsPage.apiClient.removeMyConnection(tenantId, function(result, errorText) {
			connectionsPage.__finish(result, errorText, qsTr("The connection was removed"), qsTr("The connection was not removed"))
		})
	}

	function proposeContract(tenantId, name, terms, message) {
		if (!connectionsPage.proposalsApiClient || connectionsPage.busy || tenantId === "" || name.trim() === "")
			return
		connectionsPage.busy = true
		connectionsPage.proposalsApiClient.proposeContract(tenantId, name.trim(), terms, message.trim(), function(result, errorText) {
			if (!connectionsPage)
				return
			connectionsPage.busy = false
			if (!result)
				PopupManager.addErrorMessage(errorText || qsTr("The proposal was not sent"), true)
			else
				PopupManager.addInfoMessage(qsTr("The proposal was sent to the organization"), true)
		})
	}

	function openProposeDialog(tenantId) {
		var row = connectionsPage.__rowOf(connectionsPage.connectionRows, tenantId)
		if (row && connectionsPage.proposalsApiClient)
			ModalDialogManager.openDialog(proposeDialogComp, {"tenantId": tenantId, "organizationName": row.organization})
	}

	function __rowOf(rows, rowId) {
		for (var i = 0; i < rows.length; i++) {
			if (rows[i].id === rowId)
				return rows[i]
		}
		return null
	}

	function confirmRemove(tenantId) {
		var row = connectionsPage.__rowOf(connectionsPage.connectionRows, tenantId)
		if (row && row.isRemovable)
			ModalDialogManager.openDialog(removeDialogComp, {"tenantId": tenantId, "organizationName": row.organization})
	}

	function openConnectDialog() {
		ModalDialogManager.openDialog(connectDialogComp, {})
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
		anchors.leftMargin: Style.marginXL
		anchors.right: parent.right
		anchors.rightMargin: Style.marginXL

		spacing: Style.marginM

		BaseText {
			objectName: "ProfileConnectionsSummary"
			width: parent.width
			wrapMode: Text.WordWrap
			text: qsTr("The organizations you are connected to may offer you their contracts. A connection gives them no access to your data.")
			font.pixelSize: Style.fontSizeM
			color: Style.textColor
		}

		Row {
			spacing: Style.marginM

			CustomTextField {
				id: searchInput
				objectName: "ProfileConnectionsSearch"
				width: Style.sizeHintXS
				height: Style.controlHeightM
				placeHolderText: qsTr("Search by organization")
				onTextChanged: {
					searchTimer.restart()
				}
			}

			Button {
				objectName: "ProfileConnectionsConnectButton"
				text: qsTr("Connect to an organization")
				enabled: !connectionsPage.busy && connectionsPage.apiClient !== null
				onClicked: {
					connectionsPage.openConnectDialog()
				}
			}
		}

		BaseText {
			objectName: "ProfileConnectionsRequestsTitle"
			visible: connectionsPage.__requestsTotal > 0
			text: qsTr("Waiting: %1").arg(connectionsPage.__requestsTotal)
			font.pixelSize: Style.fontSizeM
			font.bold: true
			color: Style.textColor
		}
	}

	Table {
		id: requestsTable
		objectName: "ProfileConnectionsRequests"

		anchors.top: headerColumn.bottom
		anchors.topMargin: Style.marginM
		anchors.left: parent.left
		anchors.leftMargin: Style.marginXL
		anchors.right: parent.right
		anchors.rightMargin: Style.marginXL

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
		anchors.rightMargin: Style.marginXL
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
		objectName: "ProfileConnectionsConnectionsTitle"
		anchors.top: requestsPageControls.bottom
		anchors.topMargin: visible ? Style.marginL : 0
		anchors.left: parent.left
		anchors.leftMargin: Style.marginXL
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
		anchors.leftMargin: Style.marginXL
		anchors.right: parent.right
		anchors.rightMargin: Style.marginXL
		anchors.bottom: pageControls.visible ? pageControls.top : parent.bottom
		anchors.bottomMargin: Style.marginXL

		selectable: false
		elements: connectionsPage.connectionRows
	}

	BaseText {
		objectName: "ProfileConnectionsEmpty"
		anchors.centerIn: connectionsTable
		visible: !connectionsPage.__loading && connectionsPage.__connectionsTotal === 0
		text: connectionsPage.__text !== "" ? qsTr("No organization matches") : qsTr("You are not connected to any organization")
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
			addHeader("organization", qsTr("Organization"), false, false)
			addHeader("state", qsTr("State"), false, false)
			addHeader("message", qsTr("Message"), false, false)
			addHeader("since", qsTr("Since"), false, false)
			addHeader("actions", "", false, false)
			requestsTable.setColumnContentById("actions", requestActionsComp)
			requestsTable.headers = requestsHeaders
			requestsTable.setColumnWidthPercent("organization", 22)
			requestsTable.setColumnWidthPercent("state", 24)
			requestsTable.setColumnWidthPercent("message", 22)
			requestsTable.setColumnWidthPercent("since", 13)
		}
	}

	TableHeaders {
		id: connectionsHeaders

		Component.onCompleted: {
			addHeader("organization", qsTr("Organization"), false, false)
			addHeader("channel", qsTr("Connected"), false, false)
			addHeader("since", qsTr("Since"), false, false)
			addHeader("actions", "", false, false)
			connectionsTable.setColumnContentById("actions", connectionActionsComp)
			connectionsTable.headers = connectionsHeaders
			connectionsTable.setColumnWidthPercent("organization", 28)
			connectionsTable.setColumnWidthPercent("channel", 30)
			connectionsTable.setColumnWidthPercent("since", 15)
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

				Button {
					variant: "primary"
					text: qsTr("Accept")
					visible: requestActions.kind === "invitation"
					enabled: !connectionsPage.busy
					onClicked: {
						connectionsPage.answerInvitation(requestActions.requestId, true)
					}
				}

				Button {
					text: qsTr("Decline")
					visible: requestActions.kind === "invitation"
					enabled: !connectionsPage.busy
					onClicked: {
						connectionsPage.answerInvitation(requestActions.requestId, false)
					}
				}

				Button {
					text: qsTr("Withdraw")
					visible: requestActions.kind === "request"
					enabled: !connectionsPage.busy
					onClicked: {
						connectionsPage.cancelRequest(requestActions.requestId)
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
			readonly property string tenantId: connectionActions.rowData ? (connectionActions.rowData.id || "") : ""

			Row {
				anchors.verticalCenter: parent.verticalCenter
				anchors.right: parent.right
				anchors.rightMargin: Style.marginM
				spacing: Style.marginS

				Button {
					text: qsTr("Propose a contract")
					visible: connectionsPage.proposalsApiClient !== null
					enabled: !connectionsPage.busy
					onClicked: {
						connectionsPage.openProposeDialog(connectionActions.tenantId)
					}
				}

				Button {
					text: qsTr("Remove")
					visible: connectionActions.rowData ? connectionActions.rowData.isRemovable === true : false
					enabled: !connectionsPage.busy
					onClicked: {
						connectionsPage.confirmRemove(connectionActions.tenantId)
					}
				}
			}
		}
	}

	Component {
		id: removeDialogComp

		MessageDialog {
			id: removeDialog
			property string tenantId: ""
			property string organizationName: ""
			width: Style.sizeHintM
			title: qsTr("Remove the connection")
			message: qsTr("Remove the connection to \"%1\"? It will not offer you new contracts; the contracts you have stay in force.").arg(removeDialog.organizationName)
			onFinished: {
				if (buttonId == Enums.yes && removeDialog.tenantId !== "")
					connectionsPage.removeConnection(removeDialog.tenantId)
			}
		}
	}

	// The code the organization gave, and a message to it
	Component {
		id: connectDialogComp

		Dialog {
			id: connectDialog

			width: Math.max(Style.sizeHintM, Math.min(ModalDialogManager.activeView.width - 100, Style.sizeHintXL))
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
					readonly property string message: messageInput.text.trim()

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
								objectName: "ProfileConnectionsCode"
								name: qsTr("Connection code")
								placeHolderText: qsTr("Enter code...")

								onTextChanged: {
									if (connectDialog.buttons)
										connectDialog.buttons.setButtonState(Enums.ok, codeInput.text.trim().length > 0)
								}
							}

							TextInputElementView {
								id: messageInput
								objectName: "ProfileConnectionsMessage"
								name: qsTr("Message to the organization")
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

			width: Math.max(Style.sizeHintM, Math.min(ModalDialogManager.activeView.width - 100, Style.sizeHintXL))
			title: qsTr("Propose a contract to \"%1\"").arg(proposeDialog.organizationName)

			onStarted: {
				addButton(Enums.ok, qsTr("Send proposal"), false, false, "primary")
				addButton(Enums.cancel, qsTr("Cancel"), true)
				if (proposeDialog.buttons)
					proposeDialog.buttons.setButtonState(Enums.ok, false)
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
							text: qsTr("The organization decides on your proposal. If it accepts, it prepares the contract, may change it and signs it; then you answer it on the Contracts tab.")
							font.pixelSize: Style.fontSizeS
							color: Style.inactiveTextColor
						}

						GroupElementView {
							width: parent.width

							TextInputElementView {
								id: proposalNameInput
								objectName: "ProfileProposalName"
								name: qsTr("Name of the contract")
								placeHolderText: qsTr("Enter name...")

								onTextChanged: {
									if (proposeDialog.buttons)
										proposeDialog.buttons.setButtonState(Enums.ok, proposalNameInput.text.trim().length > 0)
								}
							}

							TextInputElementView {
								id: proposalMessageInput
								objectName: "ProfileProposalMessage"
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
										objectName: "ProfileProposalTerms"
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
