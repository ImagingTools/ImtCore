// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtauthgui 1.0

/**
 * TenantOverviewPage
 *
 * The first section of an organization: what waits for its answer, answered in its row. The requests to join the
 * address book and of the users are accepted or declined in place, a proposal of a user opens for the review; the
 * first few of each kind are listed and the rest is one row that opens their section. The counts are those of the
 * badges of the menu, which the editor keeps current; the page reads the rows of a kind while its count is above 0,
 * and again after every count of the editor (refresh...): other requests may wait though their number is the same.
 * A kind shows only for a section the editor shows (shownPageIds).
 */
ViewBase {
	id: overviewPage

	commandsPanelVisible: false
	contentColor: Style.baseColor

	property string tenantId: ""
	// TenantManagementApiClient, UserConnectionsApiClient, ContractProposalsApiClient; none, no rows of its kind
	property var apiClient: null
	property var connectionsApiClient: null
	property var proposalsApiClient: null
	// The answers the user may give; without the right a row only leads to its section
	property bool canAnswerPartners: false
	property bool canAnswerUsers: false

	// The ids of the pages the editor shows: a row or a quick action leads only to one of them
	property var shownPageIds: []

	// -1 while unknown, -2 when it could not be read
	property int partnerRequestCount: -1
	property int userRequestCount: -1
	property int proposalCount: -1

	// The rows read of each kind, at most maxRows
	property int maxRows: 5
	property var partnerRequests: []
	property var userRequests: []
	property var proposals: []
	// The row whose answer is being sent
	property string busyId: ""

	property int __partnerReading: 0
	property int __userReading: 0
	property int __proposalReading: 0

	// How many of each kind wait, read together with the rows; -1 before that, the count of the badge is shown then
	property int __partnerTotal: -1
	property int __userTotal: -1
	property int __proposalTotal: -1
	// A section the editor does not show counts nothing, whatever was read of it before
	readonly property int partnerWaiting: overviewPage.__shows("AddressBook") ? overviewPage.waitingOf(overviewPage.__partnerTotal, overviewPage.partnerRequestCount) : 0
	readonly property int userWaiting: overviewPage.__shows("UserConnections") ? overviewPage.waitingOf(overviewPage.__userTotal, overviewPage.userRequestCount) : 0
	readonly property int proposalWaiting: overviewPage.__shows("ContractProposals") ? overviewPage.waitingOf(overviewPage.__proposalTotal, overviewPage.proposalCount) : 0

	readonly property int waitingCount: overviewPage.partnerWaiting + overviewPage.userWaiting + overviewPage.proposalWaiting
	readonly property bool isLoading: (overviewPage.__shows("AddressBook") && overviewPage.partnerRequestCount === -1)
		|| (overviewPage.__shows("UserConnections") && overviewPage.userRequestCount === -1)
		|| (overviewPage.__shows("ContractProposals") && overviewPage.proposalCount === -1)
	readonly property bool hasReadError: (overviewPage.__shows("AddressBook") && overviewPage.partnerRequestCount === -2)
		|| (overviewPage.__shows("UserConnections") && overviewPage.userRequestCount === -2)
		|| (overviewPage.__shows("ContractProposals") && overviewPage.proposalCount === -2)

	signal openPageRequested(string pageId)
	// A quick action: the editor opens the page and calls its function, such as invitePartner or openCreate
	signal pageActionRequested(string pageId, string functionName)
	// The quick actions the user may take
	property bool canAddPartner: false
	property bool canCreateContract: false
	signal openProposalRequested(string proposalId)
	// An answer was given: the editor counts again
	signal answered()

	function __shows(pageId) {
		return overviewPage.shownPageIds.indexOf(pageId) >= 0
	}

	// What the list says when nothing in it waits
	function emptyText(isLoading, hasReadError) {
		if (isLoading)
			return qsTr("Loading…")
		if (hasReadError)
			return qsTr("The requests could not be read. Open the sections to see them.")
		return qsTr("Nothing waits for the answer of the organization.")
	}

	function waitingOf(total, badgeCount) {
		return total >= 0 ? total : Math.max(0, badgeCount)
	}

	// The rows of a kind that are not listed, as one row leading to their section
	function moreCount(count, rows) {
		return Math.max(0, count - rows.length)
	}

	function readPartnerRequests() {
		var number = ++overviewPage.__partnerReading
		if (!overviewPage.apiClient || overviewPage.tenantId === "" || overviewPage.partnerRequestCount <= 0 || !overviewPage.__shows("AddressBook")) {
			overviewPage.partnerRequests = []
			overviewPage.__partnerTotal = -1
			return
		}
		overviewPage.apiClient.fetchAddressBookPage(overviewPage.tenantId, {"text": "", "partnerIds": [], "offset": 0, "count": overviewPage.maxRows},
			function(data, errorText) {
				if (number !== overviewPage.__partnerReading)
					return
				var rows = []
				var entries = data && data.entries ? data.entries : []
				for (var i = 0; i < entries.length; i++) {
					if (entries[i].kind === "IncomingRequest")
						rows.push(entries[i])
				}
				overviewPage.partnerRequests = rows
				overviewPage.__partnerTotal = data ? data.incomingRequestCount : -1
			})
	}

	function readUserRequests() {
		var number = ++overviewPage.__userReading
		if (!overviewPage.connectionsApiClient || overviewPage.tenantId === "" || overviewPage.userRequestCount <= 0 || !overviewPage.__shows("UserConnections")) {
			overviewPage.userRequests = []
			overviewPage.__userTotal = -1
			return
		}
		overviewPage.connectionsApiClient.fetchUserConnectionRequests(overviewPage.tenantId, {"toAnswerOnly": true, "offset": 0, "count": overviewPage.maxRows},
			function(data, errorText) {
				if (number !== overviewPage.__userReading)
					return
				overviewPage.userRequests = data && data.requests ? data.requests : []
				overviewPage.__userTotal = data ? data.totalCount : -1
			})
	}

	function readProposals() {
		var number = ++overviewPage.__proposalReading
		if (!overviewPage.proposalsApiClient || overviewPage.tenantId === "" || overviewPage.proposalCount <= 0 || !overviewPage.__shows("ContractProposals")) {
			overviewPage.proposals = []
			overviewPage.__proposalTotal = -1
			return
		}
		overviewPage.proposalsApiClient.fetchOrganizationProposals(overviewPage.tenantId, {"pendingOnly": true, "offset": 0, "count": overviewPage.maxRows},
			function(data, errorText) {
				if (number !== overviewPage.__proposalReading)
					return
				overviewPage.proposals = data && data.proposals ? data.proposals : []
				overviewPage.__proposalTotal = data ? data.totalCount : -1
			})
	}

	// The editor sets the organization, the sections and the counts one after another: each list is read once after them
	onPartnerRequestCountChanged: Qt.callLater(overviewPage.readPartnerRequests)
	onUserRequestCountChanged: Qt.callLater(overviewPage.readUserRequests)
	onProposalCountChanged: Qt.callLater(overviewPage.readProposals)
	onTenantIdChanged: overviewPage.scheduleReadAll()
	onShownPageIdsChanged: overviewPage.scheduleReadAll()
	Component.onCompleted: overviewPage.scheduleReadAll()

	// The editor counted a kind again. Deferred like the changes of the counts: a changed count reads its rows once
	function refreshPartnerRequests() {
		Qt.callLater(overviewPage.readPartnerRequests)
	}

	function refreshUserRequests() {
		Qt.callLater(overviewPage.readUserRequests)
	}

	function refreshProposals() {
		Qt.callLater(overviewPage.readProposals)
	}

	function scheduleReadAll() {
		Qt.callLater(overviewPage.readPartnerRequests)
		Qt.callLater(overviewPage.readUserRequests)
		Qt.callLater(overviewPage.readProposals)
	}

	function readAll() {
		overviewPage.readPartnerRequests()
		overviewPage.readUserRequests()
		overviewPage.readProposals()
	}

	// The rows without the answered one: it goes at once, and the rows are read again, as a new request may keep the count
	function __rowsWithout(rows, idName, id) {
		return rows.filter(function(row) { return row[idName] !== id })
	}

	function answerPartner(requestId, accept) {
		if (!overviewPage.apiClient || overviewPage.busyId !== "" || !overviewPage.canAnswerPartners)
			return
		overviewPage.busyId = requestId
		if (accept)
			overviewPage.apiClient.approveConnectionRequest(requestId, overviewPage.tenantId)
		else
			overviewPage.apiClient.rejectConnectionRequest(requestId, overviewPage.tenantId)
	}

	function answerUser(requestId, accept) {
		if (!overviewPage.connectionsApiClient || overviewPage.busyId !== "" || !overviewPage.canAnswerUsers)
			return
		overviewPage.busyId = requestId
		overviewPage.connectionsApiClient.answerUserConnectionRequest(overviewPage.tenantId, requestId, accept, function(result, errorText) {
			overviewPage.busyId = ""
			if (!result) {
				PopupManager.addErrorMessage(errorText && errorText !== "" ? errorText : qsTr("The answer was not sent"), true)
				return
			}
			overviewPage.userRequests = overviewPage.__rowsWithout(overviewPage.userRequests, "id", requestId)
			overviewPage.__userTotal = Math.max(-1, overviewPage.__userTotal - 1)
			Qt.callLater(overviewPage.readUserRequests)
			overviewPage.answered()
		})
	}

	// The answers to the address book come as signals of its client
	Connections {
		target: overviewPage.apiClient

		function onConnectionRequestApproved(connectionId) { overviewPage.__partnerAnswered() }
		function onConnectionRequestRejected() { overviewPage.__partnerAnswered() }
		function onConnectionRequestError(errorMessage) { overviewPage.__partnerFailed(errorMessage) }
		function onRequestFailed(message) { overviewPage.__partnerFailed(message) }
	}

	function __partnerAnswered() {
		if (overviewPage.busyId === "")
			return
		overviewPage.partnerRequests = overviewPage.__rowsWithout(overviewPage.partnerRequests, "requestId", overviewPage.busyId)
		overviewPage.__partnerTotal = Math.max(-1, overviewPage.__partnerTotal - 1)
		Qt.callLater(overviewPage.readPartnerRequests)
		overviewPage.busyId = ""
		overviewPage.answered()
	}

	function __partnerFailed(message) {
		if (overviewPage.busyId === "")
			return
		overviewPage.busyId = ""
		if (overviewPage.visible && message && message !== "")
			PopupManager.addErrorMessage(message, true)
	}

	CustomScrollbar {
		id: scrollbar

		z: 100
		anchors.right: flickable.right
		anchors.top: flickable.top
		anchors.bottom: flickable.bottom
		secondSize: Style.marginM
		targetItem: flickable
	}

	Flickable {
		id: flickable

		anchors.fill: parent
		anchors.margins: Style.marginXL
		contentHeight: overviewColumn.height
		boundsBehavior: Flickable.StopAtBounds
		clip: true

		Column {
			id: overviewColumn

			width: flickable.width
			spacing: Style.marginL

			BaseText {
				width: parent.width
				wrapMode: Text.WordWrap
				text: qsTr("What waits for the answer of the organization. An answer given here takes the row away.")
				font.pixelSize: Style.fontSizeS
				color: Style.inactiveTextColor
			}

			BaseText {
				id: waitingHeader

				objectName: "OverviewWaitingHeader"
				text: overviewPage.waitingCount > 0 ? qsTr("Waiting for your answer (%1)").arg(overviewPage.waitingCount) : qsTr("Waiting for your answer")
				font.pixelSize: Style.fontSizeL
				font.bold: true
			}

			Rectangle {
				id: waitingFrame

				width: parent.width
				height: waitingColumn.height
				color: Style.baseColor
				border.color: Style.borderColor
				border.width: 1
				radius: Style.radiusM

				Column {
					id: waitingColumn

					width: parent.width

					Repeater {
						model: overviewPage.partnerRequests

						delegate: TenantOverviewRow {
							objectName: "OverviewPartnerRequest_" + modelData.requestId
							width: waitingColumn.width
							kind: qsTr("Partner")
							badgeColor: Style.attentionSubtleColor
							badgeTextColor: Style.attentionColor
							title: qsTr("\"%1\" asks to join the address book").arg(modelData.partnerName || qsTr("Unknown organization"))
							description: modelData.message || ""
							primaryText: overviewPage.canAnswerPartners ? qsTr("Accept") : ""
							secondaryText: overviewPage.canAnswerPartners ? qsTr("Decline") : ""
							openText: overviewPage.canAnswerPartners ? "" : qsTr("Open")
							busy: overviewPage.busyId !== ""
							onPrimaryClicked: overviewPage.answerPartner(modelData.requestId, true)
							onSecondaryClicked: overviewPage.answerPartner(modelData.requestId, false)
							onOpenClicked: overviewPage.openPageRequested("AddressBook")
						}
					}

					TenantOverviewRow {
						id: partnerRow

						objectName: "OverviewPartnerRequests"
						width: parent.width
						visible: overviewPage.moreCount(overviewPage.partnerWaiting, overviewPage.partnerRequests) > 0
						kind: qsTr("Partner")
						badgeColor: Style.attentionSubtleColor
						badgeTextColor: Style.attentionColor
						title: overviewPage.partnerRequests.length > 0
							   ? qsTr("%n more organization(s) ask to join the address book", "", overviewPage.moreCount(overviewPage.partnerWaiting, overviewPage.partnerRequests))
							   : qsTr("%n organization(s) ask to join the address book", "", overviewPage.partnerWaiting)
						onOpenClicked: overviewPage.openPageRequested("AddressBook")
					}

					Repeater {
						model: overviewPage.userRequests

						delegate: TenantOverviewRow {
							objectName: "OverviewUserRequest_" + modelData.id
							width: waitingColumn.width
							kind: qsTr("User")
							badgeColor: Style.attentionSubtleColor
							badgeTextColor: Style.attentionColor
							title: qsTr("%1 asks to connect").arg(modelData.userName || qsTr("A user"))
							description: modelData.message || ""
							primaryText: overviewPage.canAnswerUsers ? qsTr("Accept") : ""
							secondaryText: overviewPage.canAnswerUsers ? qsTr("Decline") : ""
							openText: overviewPage.canAnswerUsers ? "" : qsTr("Open")
							busy: overviewPage.busyId !== ""
							onPrimaryClicked: overviewPage.answerUser(modelData.id, true)
							onSecondaryClicked: overviewPage.answerUser(modelData.id, false)
							onOpenClicked: overviewPage.openPageRequested("UserConnections")
						}
					}

					TenantOverviewRow {
						id: userRow

						objectName: "OverviewUserRequests"
						width: parent.width
						visible: overviewPage.moreCount(overviewPage.userWaiting, overviewPage.userRequests) > 0
						kind: qsTr("User")
						badgeColor: Style.attentionSubtleColor
						badgeTextColor: Style.attentionColor
						title: overviewPage.userRequests.length > 0
							   ? qsTr("%n more user(s) ask to connect", "", overviewPage.moreCount(overviewPage.userWaiting, overviewPage.userRequests))
							   : qsTr("%n user(s) ask to connect", "", overviewPage.userWaiting)
						onOpenClicked: overviewPage.openPageRequested("UserConnections")
					}

					Repeater {
						model: overviewPage.proposals

						delegate: TenantOverviewRow {
							objectName: "OverviewProposal_" + modelData.id
							width: waitingColumn.width
							kind: qsTr("Proposal")
							badgeColor: Style.doneSubtleColor
							badgeTextColor: Style.doneColor
							title: qsTr("\"%1\" from %2").arg(modelData.name || qsTr("Contract")).arg(modelData.userName || qsTr("a user"))
							description: modelData.message || qsTr("A user proposes a contract to the organization.")
							openText: qsTr("Review…")
							onOpenClicked: overviewPage.openProposalRequested(modelData.id)
						}
					}

					TenantOverviewRow {
						id: proposalRow

						objectName: "OverviewProposals"
						width: parent.width
						visible: overviewPage.moreCount(overviewPage.proposalWaiting, overviewPage.proposals) > 0
						kind: qsTr("Proposal")
						badgeColor: Style.doneSubtleColor
						badgeTextColor: Style.doneColor
						title: overviewPage.proposals.length > 0
							   ? qsTr("%n more proposal(s) of users wait for the review", "", overviewPage.moreCount(overviewPage.proposalWaiting, overviewPage.proposals))
							   : qsTr("%n proposal(s) of users wait for the review", "", overviewPage.proposalWaiting)
						onOpenClicked: overviewPage.openPageRequested("ContractProposals")
					}

					BaseText {
						id: emptyText

						objectName: "OverviewEmptyText"
						width: parent.width
						height: implicitHeight + 2 * Style.marginL
						visible: overviewPage.waitingCount === 0
						verticalAlignment: Text.AlignVCenter
						leftPadding: Style.marginL
						rightPadding: Style.marginL
						wrapMode: Text.WordWrap
						text: overviewPage.emptyText(overviewPage.isLoading, overviewPage.hasReadError)
						color: Style.inactiveTextColor
					}
				}
			}

			Row {
				id: quickActionsRow

				objectName: "OverviewQuickActions"
				spacing: Style.marginS
				visible: membersButton.visible || addressBookButton.visible || contractsButton.visible

				BaseText {
					anchors.verticalCenter: parent.verticalCenter
					text: qsTr("Quick actions:")
					font.pixelSize: Style.fontSizeS
					color: Style.inactiveTextColor
				}

				Button {
					id: membersButton

					objectName: "OverviewMembersButton"
					visible: overviewPage.__shows("Members")
					text: qsTr("Members and invitations")
					onClicked: overviewPage.openPageRequested("Members")
				}

				Button {
					id: addressBookButton

					objectName: "OverviewAddPartnerButton"
					visible: overviewPage.__shows("AddressBook") && overviewPage.canAddPartner
					text: qsTr("Add partner…")
					onClicked: overviewPage.pageActionRequested("AddressBook", "invitePartner")
				}

				Button {
					id: contractsButton

					objectName: "OverviewNewContractButton"
					visible: overviewPage.__shows("Contracts") && overviewPage.canCreateContract
					text: qsTr("New contract…")
					onClicked: overviewPage.pageActionRequested("Contracts", "openCreate")
				}
			}
		}
	}
}
