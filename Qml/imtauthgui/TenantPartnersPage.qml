// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtdocgui 1.0
import imtauthgui 1.0

/**
 * TenantPartnersPage
 *
 * The address book of the organization in one table: the requests waiting for an answer, the requests sent and the
 * connected organizations. Read a portion at a time (AddressBookDataProvider): the server searches by the name of the
 * other organization, orders and counts. A partner is invited by its code or found in the directory. The roles and the
 * terms of the cooperation are agreed in contracts, not here.
 */
SimpleCollectionPage {
	id: partnersPage

	entityName: qsTr("Partner")
	entityNamePlural: qsTr("Partners")
	listHeaderTitle: qsTr("Address book")
	descriptionText: qsTr("The address book of the organization. The terms of the cooperation with a partner are agreed in a contract.")
	filterPlaceholder: qsTr("Name of the organization")
	emptyText: partnersPage.filterText.trim() === ""
			   ? (AuthorizationController.connectionCodesEnabled
				  ? qsTr("No partners yet. Invite one by the code the partner gave you or find one in the directory.")
				  : qsTr("No partners yet. Find one in the directory."))
			   : qsTr("No organization of the address book has this name.")
	showCreateButton: false
	canOpenItems: false

	// The directory of the organizations can be searched: the page offers to find a partner there
	property bool canFindInDirectory: false

	signal findInDirectoryRequested()

	readonly property string listTenantId: partnersPage.model && partnersPage.model.m_id ? String(partnersPage.model.m_id) : ""
	readonly property bool __canConnect: partnersPage.stateManager ? partnersPage.stateManager.canConnectOrganization : false
	readonly property bool __canManage: partnersPage.stateManager ? partnersPage.stateManager.canManageOrganizationConnections : false

	// The partners the organization set up have their permissions from it; the server serves the organization of the session
	readonly property bool __canChangePartnerPermissions: partnersPage.listTenantId !== ""
		&& AuthorizationController.getTenantId() === partnersPage.listTenantId && PermissionsController.checkPermission("/OrganizationManagement/Add")

	// One answer at a time: the row being answered
	property string busyRowId: ""

	dataProvider: AddressBookDataProvider {
		id: addressBookProvider
		apiClient: partnersPage.apiClient
		tenantId: partnersPage.listTenantId
		rowBuilder: partnersPage
	}

	columnIds: ["partner", "state", "message", "sinceText", "actions"]
	columnNames: [qsTr("Partner"), qsTr("State"), qsTr("Message"), qsTr("Since"), ""]
	columnDelegateIds: ["actions"]
	columnDelegateComponents: [actionsCellComp]

	headerButtonsComponent: partnerButtonsComp

	onListTenantIdChanged: partnersPage.__reloadFromStart()
	onApiClientChanged: partnersPage.__reloadFromStart()

	// After the bindings of the provider took the new organization
	function __reloadFromStart() {
		if (partnersPage.selectionManager)
			partnersPage.selectionManager.clear()
		// One read with the one the page schedules for a new provider in the same step
		partnersPage.scheduleRefresh()
	}

	// The loaded rows are read again and kept until the answer, so the list keeps its place
	function __reloadKept() {
		// A read from the start is coming: it reads the rows anyway
		if (partnersPage.__refreshScheduled)
			return
		if (partnersPage.visible)
			addressBookProvider.reload()
		else
			partnersPage.refresh()
	}

	function updateGui() {
		partnersPage.__reloadKept()
	}

	// The table takes the rows as they are: the buttons of a row follow its kind, not a column
	function createRow(item) {
		return item
	}

	// Builds the row of one entry of a page; the provider calls it for every entry it receives
	function rowOf(entry) {
		var row = {}
		row.id = entry.id
		row.requestId = entry.requestId || ""
		row.connectionId = entry.connectionId || ""
		row.partnerId = entry.partnerId || ""
		row.partner = entry.partnerName || qsTr("Unknown organization")
		row.title = row.partner
		row.isSetUpByOrganization = entry.isSetUpByOrganization === true
		row.message = entry.message || ""
		row.since = entry.since || ""
		row.sinceText = entry.since ? ContractTexts.dateText(entry.since) : ""
		if (entry.kind === "IncomingRequest") {
			row.kind = "incomingRequest"
			row.state = qsTr("Waiting for your answer")
		}
		else if (entry.kind === "OutgoingRequest") {
			row.kind = "outgoingRequest"
			row.state = qsTr("Waiting for the partner")
		}
		else {
			row.kind = "partner"
			row.state = qsTr("In the address book")
		}
		return row
	}

	// Notifications come in bursts and while the page is hidden: one reading when it is shown serves them all
	property bool __updatePending: false

	function __updateWhenVisible() {
		if (partnersPage.visible)
			updateTimer.restart()
		else
			partnersPage.__updatePending = true
	}

	onVisibleChanged: {
		if (partnersPage.visible && partnersPage.__updatePending) {
			partnersPage.__updatePending = false
			updateTimer.restart()
		}
	}

	Timer {
		id: updateTimer
		interval: 100
		onTriggered: {
			partnersPage.updateGui()
		}
	}

	function __done(message) {
		partnersPage.busyRowId = ""
		if (message !== "")
			PopupManager.addSuccessMessage(message, true)
		partnersPage.__updateWhenVisible()
	}

	Connections {
		target: partnersPage.apiClient

		function onConnectionRequestCreated(requestId) {
			partnersPage.__sentCode = ""
			partnersPage.__sentMessage = ""
			partnersPage.__done(qsTr("The request was sent to the partner"))
		}
		function onConnectionRequestApproved(connectionId) { partnersPage.__done(qsTr("The partner was added to the address book")) }
		function onConnectionRequestRejected() { partnersPage.__done(qsTr("The request was declined")) }
		function onConnectionRequestCanceled() { partnersPage.__done(qsTr("The request was withdrawn")) }

		function onConnectionRemoved(connectionId) {
			// Keyed by the connection, as the notification of the same removal: one message for both
			PopupManager.addSuccessMessage(qsTr("The partner was removed from the address book"), true, "connection-removed-" + connectionId)
			partnersPage.__done("")
		}

		function onConnectionRequestError(errorMessage) {
			partnersPage.busyRowId = ""
			PopupManager.addErrorMessage(errorMessage, true)
		}

		function onRequestFailed(message) {
			partnersPage.busyRowId = ""
			if (message && message !== "")
				PopupManager.addErrorMessage(message, true)
			partnersPage.__updateWhenVisible()
		}

		function onSubscriptionConnectionCodesChanged(notification) { partnersPage.__updateWhenVisible() }
		function onSubscriptionsResumed() { partnersPage.__updateWhenVisible() }
	}

	// The request being sent; kept after a refusal, so it is not typed again
	property string __sentCode: ""
	property string __sentMessage: ""

	function invitePartner() {
		ModalDialogManager.openDialog(inviteDialogComp, {"initialCode": partnersPage.__sentCode, "initialMessage": partnersPage.__sentMessage})
	}

	function answer(rowId, accept) {
		var row = partnersPage.__findItemById(rowId)
		if (!row || !partnersPage.apiClient || row.kind !== "incomingRequest")
			return
		partnersPage.busyRowId = rowId
		if (accept)
			partnersPage.apiClient.approveConnectionRequest(row.requestId, partnersPage.listTenantId)
		else
			partnersPage.apiClient.rejectConnectionRequest(row.requestId, partnersPage.listTenantId)
	}

	function withdraw(rowId) {
		var row = partnersPage.__findItemById(rowId)
		if (!row || !partnersPage.apiClient || row.kind !== "outgoingRequest")
			return
		partnersPage.busyRowId = rowId
		partnersPage.apiClient.cancelConnectionRequest(row.requestId, partnersPage.listTenantId)
	}

	function changePermissions(rowId) {
		var row = partnersPage.__findItemById(rowId)
		if (row && row.isSetUpByOrganization && partnersPage.apiClient && partnersPage.__canChangePartnerPermissions)
			ModalDialogManager.openDialog(permissionsDialogComp, {"apiClient": partnersPage.apiClient, "partnerId": row.partnerId, "partnerName": row.partner})
	}

	function removePartner(rowId) {
		var row = partnersPage.__findItemById(rowId)
		if (!row || row.kind !== "partner")
			return
		ModalDialogManager.openDialog(removeDialogComp, {"rowId": rowId, "connectionId": row.connectionId, "partnerName": row.partner})
	}

	Component {
		id: partnerButtonsComp

		Flow {
			id: partnerButtons

			width: Math.min(partnersPage.commandsLineWidth(partnerButtons), partnersPage.contentWidth)
			spacing: Style.marginL

			Text {
				objectName: "PartnersInviteButton"
				text: qsTr("Invite partner")
				visible: partnersPage.__canConnect && AuthorizationController.connectionCodesEnabled
				width: Math.min(implicitWidth, partnersPage.contentWidth)
				elide: Text.ElideRight
				font.pixelSize: Style.fontSizeM
				font.bold: true
				color: Style.linkColor

				ClickArea {
					anchors.fill: parent
					anchors.margins: -Style.spacingXS
					onClicked: {
						partnersPage.invitePartner()
					}
				}
			}

			Text {
				objectName: "PartnersFindInDirectoryButton"
				text: qsTr("Find in the directory")
				visible: partnersPage.__canConnect && partnersPage.canFindInDirectory
				width: Math.min(implicitWidth, partnersPage.contentWidth)
				elide: Text.ElideRight
				font.pixelSize: Style.fontSizeM
				font.bold: true
				color: Style.linkColor

				ClickArea {
					anchors.fill: parent
					anchors.margins: -Style.spacingXS
					onClicked: {
						partnersPage.findInDirectoryRequested()
					}
				}
			}
		}
	}

	Component {
		id: actionsCellComp

		TableCellDelegateBase {
			id: actionsCell
			readonly property var rowData: actionsCell.getRowData()
			readonly property string rowId: actionsCell.rowData ? (actionsCell.rowData.id || "") : ""
			readonly property string kind: actionsCell.rowData ? (actionsCell.rowData.kind || "") : ""
			readonly property bool isSetUpByOrganization: actionsCell.rowData ? actionsCell.rowData.isSetUpByOrganization === true : false
			readonly property bool free: partnersPage.busyRowId === ""
			// Only the selected row has a Tab stop: the arrow keys move the selection
			readonly property bool isSelected: actionsCell.rowDelegate !== null && actionsCell.rowDelegate.selected

			Row {
				anchors.verticalCenter: parent.verticalCenter
				anchors.right: parent.right
				anchors.rightMargin: Style.marginM
				spacing: Style.marginS

				Button {
					variant: "primary"
					text: qsTr("Accept")
					visible: actionsCell.kind === "incomingRequest"
					enabled: actionsCell.free && partnersPage.__canManage
					activeFocusOnTab: actionsCell.isSelected
					onClicked: {
						partnersPage.answer(actionsCell.rowId, true)
					}
				}

				Button {
					text: qsTr("Decline")
					visible: actionsCell.kind === "incomingRequest"
					enabled: actionsCell.free && partnersPage.__canManage
					activeFocusOnTab: actionsCell.isSelected
					onClicked: {
						partnersPage.answer(actionsCell.rowId, false)
					}
				}

				Button {
					text: qsTr("Withdraw")
					visible: actionsCell.kind === "outgoingRequest"
					enabled: actionsCell.free && partnersPage.__canConnect
					activeFocusOnTab: actionsCell.isSelected
					onClicked: {
						partnersPage.withdraw(actionsCell.rowId)
					}
				}

				Button {
					objectName: "PartnerPermissionsButton"
					text: qsTr("Permissions")
					visible: partnersPage.__canChangePartnerPermissions && actionsCell.isSetUpByOrganization
					enabled: actionsCell.free
					onClicked: {
						partnersPage.changePermissions(actionsCell.rowId)
					}
				}

				Button {
					text: qsTr("Remove")
					visible: actionsCell.kind === "partner"
					enabled: actionsCell.free && partnersPage.__canManage
					activeFocusOnTab: actionsCell.isSelected
					onClicked: {
						partnersPage.removePartner(actionsCell.rowId)
					}
				}
			}
		}
	}

	Component {
		id: inviteDialogComp

		PartnerInviteDialog {
			id: inviteDialog
			title: qsTr("Invite partner")
			onFinished: {
				if (buttonId == Enums.ok && partnersPage.apiClient && inviteDialog.contentItem) {
					partnersPage.busyRowId = "invite"
					partnersPage.__sentCode = inviteDialog.contentItem.code
					partnersPage.__sentMessage = inviteDialog.contentItem.message
					partnersPage.apiClient.createConnectionRequest(partnersPage.listTenantId, inviteDialog.contentItem.code, inviteDialog.contentItem.message, "")
				}
			}
		}
	}

	Component {
		id: permissionsDialogComp

		PartnerPermissionsDialog {
		}
	}

	Component {
		id: removeDialogComp

		MessageDialog {
			id: removeDialog
			property string rowId: ""
			property string connectionId: ""
			property string partnerName: ""
			width: Style.sizeHintM
			title: qsTr("Remove partner")
			message: qsTr("Remove \"%1\" from the address book? The contracts with this organization stay in force.").arg(removeDialog.partnerName)
			onFinished: {
				if (buttonId == Enums.yes && removeDialog.connectionId !== "" && partnersPage.apiClient) {
					partnersPage.busyRowId = removeDialog.rowId
					partnersPage.apiClient.removeConnection(removeDialog.connectionId, partnersPage.listTenantId)
				}
			}
		}
	}
}
