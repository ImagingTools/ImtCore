// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtauthgui 1.0

/**
 * TenantContractProposalsPage
 *
 * The contracts the users proposed to the organization, the pending ones first. Who edits the contracts accepts one,
 * which makes a draft of a contract with people with the user in its list (contractCreated), or declines it with a
 * reason. The list is read a page at a time, searched and counted by the server; the terms come with one proposal.
 */
Item {
	id: proposalsPage

	anchors.fill: parent

	// ContractProposalsApiClient
	property var apiClient: null
	property string tenantId: ""
	// TenantEditorStateManager: who accepts and declines
	property var stateManager: null

	readonly property bool canAnswer: proposalsPage.stateManager ? proposalsPage.stateManager.canEditContracts === true : false

	// An accepted proposal made this draft
	signal contractCreated(string contractId)
	// After every read: the badge counts the proposals waiting
	signal proposalsRead()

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
		if (!proposalsPage.apiClient || proposalsPage.tenantId === "")
			return
		if (proposalsPage.__loading) {
			proposalsPage.__refreshNeeded = true
			return
		}
		proposalsPage.__loading = true
		var generation = ++proposalsPage.__requestGeneration
		var client = proposalsPage.apiClient
		var tenantId = proposalsPage.tenantId
		var offset = proposalsPage.__offset
		var request = {"text": proposalsPage.__text, "offset": offset, "count": proposalsPage.__pageSize}
		client.fetchOrganizationProposals(tenantId, request, function(data, errorText) {
			if (!proposalsPage || !proposalsPage.__isCurrent(generation, client, tenantId))
				return
			if (data) {
				proposalsPage.__totalCount = data.totalCount
				proposalsPage.__setRows(data.proposals)
				proposalsPage.proposalsRead()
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

	function __isCurrent(generation, client, tenantId) {
		return generation === proposalsPage.__requestGeneration && client === proposalsPage.apiClient && tenantId === proposalsPage.tenantId
	}

	function __setRows(proposals) {
		var rows = []
		for (var i = 0; i < proposals.length; i++) {
			var proposal = proposals[i]
			rows.push({"id": proposal.id,
					   "name": proposal.name || "",
					   "user": proposal.userName || "",
					   "state": ContractTexts.proposalStatusText(proposal.status),
					   "message": proposal.message || "",
					   "since": ContractTexts.dateText(proposal.createdAt),
					   "isPending": proposal.status === "Pending"})
		}
		proposalsPage.rows = rows
	}

	function __restart() {
		proposalsPage.__requestGeneration++
		proposalsPage.__loading = false
		proposalsPage.__refreshNeeded = false
		proposalsPage.__offset = 0
		proposalsPage.__totalCount = 0
		proposalsPage.rows = []
		if (proposalsPage.visible)
			Qt.callLater(proposalsPage.updateGui)
	}

	onApiClientChanged: proposalsPage.__restart()
	onTenantIdChanged: proposalsPage.__restart()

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

	function accept(proposalId) {
		if (!proposalsPage.apiClient || proposalsPage.busy || !proposalsPage.canAnswer)
			return
		proposalsPage.busy = true
		proposalsPage.apiClient.acceptProposal(proposalsPage.tenantId, proposalId, function(result, errorText) {
			if (!proposalsPage)
				return
			proposalsPage.busy = false
			if (!result) {
				PopupManager.addErrorMessage(errorText || qsTr("The proposal was not accepted"), true)
			} else {
				PopupManager.addInfoMessage(qsTr("A draft of the contract was made of the proposal. Check it and sign it."), true)
				if (result.contractId)
					proposalsPage.contractCreated(result.contractId)
			}
			proposalsPage.updateGui()
		})
	}

	function decline(proposalId, reason) {
		if (!proposalsPage.apiClient || proposalsPage.busy || !proposalsPage.canAnswer)
			return
		proposalsPage.busy = true
		proposalsPage.apiClient.declineProposal(proposalsPage.tenantId, proposalId, reason.trim(), function(result, errorText) {
			if (!proposalsPage)
				return
			proposalsPage.busy = false
			if (!result)
				PopupManager.addErrorMessage(errorText || qsTr("The proposal was not declined"), true)
			else
				PopupManager.addInfoMessage(qsTr("The proposal was declined"), true)
			proposalsPage.updateGui()
		})
	}

	function __rowOf(proposalId) {
		for (var i = 0; i < proposalsPage.rows.length; i++) {
			if (proposalsPage.rows[i].id === proposalId)
				return proposalsPage.rows[i]
		}
		return null
	}

	function openProposal(proposalId) {
		var row = proposalsPage.__rowOf(proposalId)
		if (row)
			ModalDialogManager.openDialog(proposalDialogComp, {"row": row})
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
			objectName: "TenantProposalsSummary"
			width: parent.width
			wrapMode: Text.WordWrap
			text: qsTr("Contracts the users connected to the organization propose. An accepted proposal becomes a draft of a contract with the user; the organization signs it, then the user answers it.")
			font.pixelSize: Style.fontSizeM
			color: Style.textColor
		}

		CustomTextField {
			id: searchInput
			objectName: "TenantProposalsSearch"
			width: Style.sizeHintXS
			height: Style.controlHeightM
			placeHolderText: qsTr("Search by name or user")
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
		objectName: "TenantProposalsEmpty"
		anchors.centerIn: proposalsTable
		visible: !proposalsPage.__loading && proposalsPage.__totalCount === 0
		text: proposalsPage.__text !== "" ? qsTr("No proposal matches") : qsTr("No user has proposed a contract")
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
			addHeader("user", qsTr("User"), false, false)
			addHeader("state", qsTr("State"), false, false)
			addHeader("message", qsTr("Message"), false, false)
			addHeader("since", qsTr("Since"), false, false)
			addHeader("actions", "", false, false)
			proposalsTable.setColumnContentById("actions", proposalActionsComp)
			proposalsTable.headers = proposalsHeaders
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
				text: qsTr("Open")
				enabled: !proposalsPage.busy
				onClicked: {
					proposalsPage.openProposal(proposalActions.rowData.id)
				}
			}
		}
	}

	// The terms of a proposal and the answer of the organization
	Component {
		id: proposalDialogComp

		Dialog {
			id: proposalDialog

			// A row of the list
			property var row: null
			// The proposal with its terms, read when the dialog opens
			property var proposal: null

			readonly property bool canAnswer: proposalsPage.canAnswer && proposalDialog.row !== null && proposalDialog.row.isPending === true

			width: Math.max(Style.sizeHintM, Math.min(ModalDialogManager.activeView.width - 100, Style.sizeHintXL))
			title: proposalDialog.row ? proposalDialog.row.name : qsTr("Proposal")

			onStarted: {
				if (proposalDialog.canAnswer) {
					addButton(Enums.yes, qsTr("Accept"), false, false, "primary")
					addButton(Enums.no, qsTr("Decline"), false, false)
				}
				addButton(Enums.cancel, qsTr("Close"), true)
				if (proposalsPage.apiClient && proposalDialog.row) {
					proposalsPage.apiClient.fetchProposal(proposalDialog.row.id, proposalsPage.tenantId, function(data, errorText) {
						if (!proposalDialog)
							return
						proposalDialog.proposal = data ? data.proposal : null
						// The answer waits until the terms are shown
						if (proposalDialog.proposal && proposalDialog.buttons && proposalDialog.canAnswer) {
							proposalDialog.buttons.setButtonState(Enums.yes, true)
							proposalDialog.buttons.setButtonState(Enums.no, true)
						}
						if (!data && errorText)
							PopupManager.addErrorMessage(errorText, true)
					})
				}
			}

			onFinished: {
				if (!proposalDialog.row)
					return
				if (buttonId === Enums.yes)
					proposalsPage.accept(proposalDialog.row.id)
				else if (buttonId === Enums.no && proposalDialog.contentItem)
					proposalsPage.decline(proposalDialog.row.id, proposalDialog.contentItem.reason)
			}

			contentComp: Component {
				Item {
					id: proposalContent

					width: proposalDialog.width
					height: Math.min(contentColumn.height + 2 * Style.marginXL, ModalDialogManager.activeView.height - 200)

					readonly property string reason: reasonInput.text

					Flickable {
						anchors.fill: parent
						anchors.margins: Style.marginXL
						contentHeight: contentColumn.height
						clip: true

						Column {
							id: contentColumn

							width: parent.width
							spacing: Style.marginM

							BaseText {
								width: parent.width
								wrapMode: Text.WordWrap
								text: proposalDialog.row ? qsTr("Proposed by %1 · %2").arg(proposalDialog.row.user).arg(proposalDialog.row.state) : ""
								font.pixelSize: Style.fontSizeM
								color: Style.textColor
							}

							BaseText {
								objectName: "TenantProposalMessage"
								width: parent.width
								wrapMode: Text.WordWrap
								visible: text !== ""
								text: proposalDialog.row ? proposalDialog.row.message : ""
								font.pixelSize: Style.fontSizeM
								color: Style.inactiveTextColor
							}

							BaseText {
								objectName: "TenantProposalTerms"
								width: parent.width
								wrapMode: Text.WordWrap
								text: proposalDialog.proposal ? (proposalDialog.proposal.terms || qsTr("The proposal has no terms text.")) : qsTr("Loading...")
								font.pixelSize: Style.fontSizeM
								color: Style.textColor
							}

							BaseText {
								width: parent.width
								wrapMode: Text.WordWrap
								visible: proposalDialog.canAnswer
								text: qsTr("If you decline, you may tell the user why:")
								font.pixelSize: Style.fontSizeS
								color: Style.inactiveTextColor
							}

							TextEditCustom {
								id: reasonInput
								objectName: "TenantProposalReason"
								width: parent.width
								height: 3 * Style.controlHeightS
								visible: proposalDialog.canAnswer
								isDinamicHeight: false
							}
						}
					}
				}
			}
		}
	}
}
