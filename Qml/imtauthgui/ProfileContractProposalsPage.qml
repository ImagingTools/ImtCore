// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtauthgui 1.0

/**
 * ProfileContractProposalsPage
 *
 * Proposals tab of the ProfileView: the contracts the signed in user proposed to the organizations, the pending ones
 * first. A pending one may be taken back; an accepted one became a draft the organization signs, then the user answers
 * it among its contracts. The list is read a page at a time, searched and counted by the server.
 */
Item {
	id: proposalsPage

	anchors.fill: parent

	// ContractProposalsApiClient
	property var apiClient: null

	property var rows: []
	property int __totalCount: 0
	readonly property int __pageSize: 50
	property int __offset: 0
	property string __text: ""
	property bool __loading: false
	property bool __refreshNeeded: false
	property int __requestGeneration: 0
	// A command is being sent: the next waits for it
	property bool busy: false

	// A second reading waits for the first
	function updateGui() {
		if (!proposalsPage.apiClient)
			return
		if (proposalsPage.__loading) {
			proposalsPage.__refreshNeeded = true
			return
		}
		proposalsPage.__loading = true
		var generation = ++proposalsPage.__requestGeneration
		var client = proposalsPage.apiClient
		var offset = proposalsPage.__offset
		var request = {"text": proposalsPage.__text, "offset": offset, "count": proposalsPage.__pageSize}
		client.fetchMyProposals(request, function(data, errorText) {
			if (!proposalsPage || generation !== proposalsPage.__requestGeneration || client !== proposalsPage.apiClient)
				return
			if (data) {
				proposalsPage.__totalCount = data.totalCount
				proposalsPage.__setRows(data.proposals)
			} else {
				proposalsPage.__totalCount = 0
				proposalsPage.rows = []
				if (errorText)
					PopupManager.addErrorMessage(errorText, true)
			}
			proposalsPage.__loading = false
			var refreshNeeded = proposalsPage.__refreshNeeded
			proposalsPage.__refreshNeeded = false
			// The page is past the end after a change: the last page is read
			if (offset > 0 && offset >= proposalsPage.__totalCount) {
				proposalsPage.__offset = Math.floor(Math.max(0, proposalsPage.__totalCount - 1) / proposalsPage.__pageSize) * proposalsPage.__pageSize
				refreshNeeded = true
			}
			if (refreshNeeded)
				proposalsPage.updateGui()
		})
	}

	function __setRows(proposals) {
		var rows = []
		for (var i = 0; i < proposals.length; i++) {
			var proposal = proposals[i]
			rows.push({"id": proposal.id,
					   "name": proposal.name || "",
					   "organization": proposal.tenantName || "",
					   "state": ContractTexts.proposalStatusText(proposal.status),
					   "answer": proposal.reason || "",
					   "since": ContractTexts.dateText(proposal.createdAt),
					   "isPending": proposal.status === "Pending"})
		}
		proposalsPage.rows = rows
	}

	onApiClientChanged: {
		proposalsPage.__requestGeneration++
		proposalsPage.__loading = false
		proposalsPage.__refreshNeeded = false
		proposalsPage.__offset = 0
		if (proposalsPage.visible)
			Qt.callLater(proposalsPage.updateGui)
	}

	onVisibleChanged: {
		if (proposalsPage.visible)
			proposalsPage.updateGui()
	}

	// The search starts again from the first page
	function setFilter(text) {
		if (proposalsPage.__text === text)
			return
		proposalsPage.__text = text
		proposalsPage.__offset = 0
		proposalsPage.updateGui()
	}

	function withdraw(proposalId) {
		if (!proposalsPage.apiClient || proposalsPage.busy)
			return
		proposalsPage.busy = true
		proposalsPage.apiClient.withdrawProposal(proposalId, function(result, errorText) {
			if (!proposalsPage)
				return
			proposalsPage.busy = false
			if (!result)
				PopupManager.addErrorMessage(errorText || qsTr("The proposal was not withdrawn"), true)
			else
				PopupManager.addInfoMessage(qsTr("The proposal was withdrawn"), true)
			proposalsPage.updateGui()
		})
	}

	// The search waits until the user stops typing
	Timer {
		id: searchTimer
		interval: 400
		onTriggered: {
			proposalsPage.setFilter(searchInput.text.trim())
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
			objectName: "ProfileProposalsSummary"
			width: parent.width
			wrapMode: Text.WordWrap
			text: qsTr("Propose a contract to an organization on the Organizations tab. Once it accepts, it prepares the contract and signs it; then you answer it on the Contracts tab.")
			font.pixelSize: Style.fontSizeM
			color: Style.textColor
		}

		CustomTextField {
			id: searchInput
			objectName: "ProfileProposalsSearch"
			width: Style.sizeHintXS
			height: Style.controlHeightM
			placeHolderText: qsTr("Search by name or organization")
			onTextChanged: {
				searchTimer.restart()
			}
		}
	}

	Table {
		id: proposalsTable

		anchors.top: headerColumn.bottom
		anchors.topMargin: Style.marginM
		anchors.left: parent.left
		anchors.leftMargin: Style.marginXL
		anchors.right: parent.right
		anchors.rightMargin: Style.marginXL
		anchors.bottom: pageControls.visible ? pageControls.top : parent.bottom
		anchors.bottomMargin: Style.marginXL

		selectable: false
		elements: proposalsPage.rows
	}

	BaseText {
		objectName: "ProfileProposalsEmpty"
		anchors.centerIn: proposalsTable
		visible: !proposalsPage.__loading && proposalsPage.__totalCount === 0
		text: proposalsPage.__text !== "" ? qsTr("No proposal matches") : qsTr("You have not proposed any contract")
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
		visible: proposalsPage.__totalCount > proposalsPage.__pageSize

		BaseText {
			anchors.verticalCenter: parent.verticalCenter
			text: qsTr("%1–%2 of %3").arg(proposalsPage.__offset + 1)
				.arg(Math.min(proposalsPage.__offset + proposalsPage.__pageSize, proposalsPage.__totalCount)).arg(proposalsPage.__totalCount)
			font.pixelSize: Style.fontSizeS
			color: Style.inactiveTextColor
		}
		Button {
			text: qsTr("Previous")
			enabled: !proposalsPage.__loading && proposalsPage.__offset > 0
			onClicked: {
				proposalsPage.__offset = Math.max(0, proposalsPage.__offset - proposalsPage.__pageSize)
				proposalsPage.updateGui()
			}
		}
		Button {
			text: qsTr("Next")
			enabled: !proposalsPage.__loading && proposalsPage.__offset + proposalsPage.__pageSize < proposalsPage.__totalCount
			onClicked: {
				proposalsPage.__offset += proposalsPage.__pageSize
				proposalsPage.updateGui()
			}
		}
	}

	TableHeaders {
		id: proposalsHeaders

		Component.onCompleted: {
			addHeader("name", qsTr("Contract"), false, false)
			addHeader("organization", qsTr("Organization"), false, false)
			addHeader("state", qsTr("State"), false, false)
			addHeader("answer", qsTr("Answer"), false, false)
			addHeader("since", qsTr("Since"), false, false)
			addHeader("actions", "", false, false)
			proposalsTable.setColumnContentById("actions", proposalActionsComp)
			proposalsTable.headers = proposalsHeaders
			proposalsTable.setColumnWidthPercent("name", 24)
			proposalsTable.setColumnWidthPercent("organization", 16)
			proposalsTable.setColumnWidthPercent("state", 22)
			proposalsTable.setColumnWidthPercent("answer", 10)
			proposalsTable.setColumnWidthPercent("since", 13)
		}
	}

	Component {
		id: proposalActionsComp

		TableCellDelegateBase {
			id: proposalActions

			readonly property var rowData: proposalActions.getRowData()

			Button {
				anchors.verticalCenter: parent.verticalCenter
				anchors.right: parent.right
				anchors.rightMargin: Style.marginM
				text: qsTr("Withdraw")
				visible: proposalActions.rowData ? proposalActions.rowData.isPending === true : false
				enabled: !proposalsPage.busy
				onClicked: {
					proposalsPage.withdraw(proposalActions.rowData.id)
				}
			}
		}
	}
}
