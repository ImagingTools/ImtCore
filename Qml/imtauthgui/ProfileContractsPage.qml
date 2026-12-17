// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtauthgui 1.0

/**
 * ProfileContractsPage
 *
 * Contracts tab of the ProfileView: the contracts of the signed in user from every organization, the ones whose list
 * has the user and the internal ones binding a group of the user. The ones in force the user did not answer come first.
 * The list is read a page at a time, searched and counted by the server. A row opens the terms, which the user accepts
 * or refuses with a reason.
 */
Item {
	id: contractsPage

	anchors.fill: parent

	// ContractsApiClient
	property var apiClient: null

	property var contractRows: []
	// The contracts of the rows, by their IDs
	property var __contractsById: null
	property int __totalCount: 0
	// The contracts in force the user did not answer, whatever the search
	property int unansweredCount: 0
	readonly property int __pageSize: 50
	property int __offset: 0
	property string __text: ""
	// Empty for every answer
	property string __state: ""
	property bool __loading: false
	property bool __refreshNeeded: false
	property int __requestGeneration: 0
	// An answer is being sent: the next waits for it
	property bool answering: false

	// After every read: the count of the contracts to answer, also when it did not change here
	signal unansweredCountRead(int count)

	function updateGui() {
		if (!contractsPage.apiClient)
			return
		if (contractsPage.__loading) {
			contractsPage.__refreshNeeded = true
			return
		}
		contractsPage.__loading = true
		var generation = ++contractsPage.__requestGeneration
		var client = contractsPage.apiClient
		var offset = contractsPage.__offset
		var request = {"text": contractsPage.__text, "state": contractsPage.__state, "offset": offset, "count": contractsPage.__pageSize}
		client.fetchMyContracts(request, function(data, errorText) {
			if (!contractsPage || generation !== contractsPage.__requestGeneration || client !== contractsPage.apiClient)
				return
			contractsPage.__loading = false
			var refreshNeeded = contractsPage.__refreshNeeded
			contractsPage.__refreshNeeded = false
			if (data) {
				contractsPage.__totalCount = data.totalCount
				contractsPage.unansweredCount = data.unansweredCount
				contractsPage.__setRows(data.contracts)
				contractsPage.unansweredCountRead(data.unansweredCount)
				// The page is past the end after a change: the last page is read
				if (offset > 0 && offset >= contractsPage.__totalCount) {
					contractsPage.__offset = Math.floor(Math.max(0, contractsPage.__totalCount - 1) / contractsPage.__pageSize) * contractsPage.__pageSize
					refreshNeeded = true
				}
			} else {
				contractsPage.__setRows([])
				contractsPage.__totalCount = 0
				if (errorText)
					PopupManager.addErrorMessage(errorText, true)
			}
			if (refreshNeeded)
				contractsPage.updateGui()
		})
	}

	function __setRows(contracts) {
		var rows = []
		var byId = {}
		for (var i = 0; i < contracts.length; i++) {
			var contract = contracts[i]
			byId[contract.id] = contract
			rows.push({"id": contract.id,
					   "name": contract.number ? contract.number + " · " + (contract.name || "") : (contract.name || ""),
					   "organization": contract.organizationName || "",
					   "state": ContractTexts.contractStateText(contract.state),
					   "period": ContractTexts.periodText(contract.effectiveStart, contract.endedAt || contract.periodEnd),
					   "answer": ContractTexts.myContractAnswerText(contract),
					   "answered": ContractTexts.dateText(contract.answeredAt)})
		}
		contractsPage.__contractsById = byId
		contractsPage.contractRows = rows
	}

	onApiClientChanged: {
		contractsPage.__requestGeneration++
		contractsPage.__loading = false
		contractsPage.__refreshNeeded = false
		contractsPage.__offset = 0
		if (contractsPage.visible)
			Qt.callLater(contractsPage.updateGui)
	}

	onVisibleChanged: {
		if (contractsPage.visible)
			contractsPage.updateGui()
	}

	// The search starts again from the first page
	function setFilter(text, state) {
		if (contractsPage.__text === text && contractsPage.__state === state)
			return
		contractsPage.__text = text
		contractsPage.__state = state
		contractsPage.__offset = 0
		contractsPage.updateGui()
	}

	function contractOf(contractId) {
		return contractsPage.__contractsById ? (contractsPage.__contractsById[contractId] || null) : null
	}

	// A contract in force: the user accepts what asks for the acceptance, or what it refused before
	function canAccept(contract) {
		return !!contract && (contract.state === "Signed" || contract.state === "Active") && contract.memberState !== "Accepted"
				&& (contract.isAnswerAsked === true || contract.memberState === "Declined")
	}

	function canRefuse(contract) {
		return !!contract && (contract.state === "Signed" || contract.state === "Active") && contract.memberState !== "Declined"
	}

	function openContract(contractId) {
		var contract = contractsPage.contractOf(contractId)
		if (contract)
			ModalDialogManager.openDialog(contractDialogComp, {"contract": contract})
	}

	// A refusal gives its reason; the list is read again after the answer
	function answer(contract, isAccepted, comment) {
		if (!contractsPage.apiClient || contractsPage.answering || !contract)
			return
		if (!isAccepted && (comment || "").trim() === "")
			return
		contractsPage.answering = true
		contractsPage.apiClient.answerMyContract(contract.id, contract.revision || 0, isAccepted, isAccepted ? "" : comment.trim(), function(result, errorText) {
			if (!contractsPage)
				return
			contractsPage.answering = false
			if (!result) {
				PopupManager.addErrorMessage(errorText || qsTr("The answer was not sent"), true)
			} else {
				PopupManager.addInfoMessage(isAccepted ? qsTr("You accepted the contract") : qsTr("You refused the contract"), true)
			}
			contractsPage.updateGui()
		})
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
			contractsPage.setFilter(searchInput.text.trim(), state === "All" ? "" : state)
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
			objectName: "ProfileContractsSummary"
			width: parent.width
			wrapMode: Text.WordWrap
			text: contractsPage.unansweredCount > 0
				  ? qsTr("Contracts waiting for your answer: %1").arg(contractsPage.unansweredCount)
				  : qsTr("The contracts of the organizations with you, and of your groups in them.")
			font.pixelSize: Style.fontSizeM
			font.bold: contractsPage.unansweredCount > 0
			color: Style.textColor
		}

		Row {
			spacing: Style.marginM

			CustomTextField {
				id: searchInput
				objectName: "ProfileContractsSearch"
				width: Style.sizeHintXS
				height: Style.controlHeightM
				placeHolderText: qsTr("Search by name or organization")
				onTextChanged: {
					searchTimer.restart()
				}
			}

			ComboBox {
				id: stateCb
				objectName: "ProfileContractsState"
				width: Style.sizeHintXXS
				height: Style.controlHeightM
				model: stateChoices
				currentIndex: 0
				onCurrentIndexChanged: {
					searchTimer.restart()
				}
			}
		}
	}

	Table {
		id: contractsTable

		anchors.top: headerColumn.bottom
		anchors.topMargin: Style.marginM
		anchors.left: parent.left
		anchors.leftMargin: Style.marginXL
		anchors.right: parent.right
		anchors.rightMargin: Style.marginXL
		anchors.bottom: pageControls.visible ? pageControls.top : parent.bottom
		anchors.bottomMargin: Style.marginXL

		elements: contractsPage.contractRows

		onDoubleClicked: {
			if (index >= 0 && index < contractsPage.contractRows.length)
				contractsPage.openContract(contractsPage.contractRows[index].id)
		}
	}

	BaseText {
		anchors.centerIn: contractsTable
		visible: !contractsPage.__loading && contractsPage.__totalCount === 0
		text: contractsPage.__text !== "" || contractsPage.__state !== "" ? qsTr("No contract matches") : qsTr("You have no contracts")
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
		visible: contractsPage.__totalCount > contractsPage.__pageSize

		BaseText {
			anchors.verticalCenter: parent.verticalCenter
			text: qsTr("%1–%2 of %3").arg(contractsPage.__offset + 1)
				.arg(Math.min(contractsPage.__offset + contractsPage.__pageSize, contractsPage.__totalCount)).arg(contractsPage.__totalCount)
			font.pixelSize: Style.fontSizeS
			color: Style.inactiveTextColor
		}
		Button {
			text: qsTr("Previous")
			enabled: !contractsPage.__loading && contractsPage.__offset > 0
			onClicked: {
				contractsPage.__offset = Math.max(0, contractsPage.__offset - contractsPage.__pageSize)
				contractsPage.updateGui()
			}
		}
		Button {
			text: qsTr("Next")
			enabled: !contractsPage.__loading && contractsPage.__offset + contractsPage.__pageSize < contractsPage.__totalCount
			onClicked: {
				contractsPage.__offset += contractsPage.__pageSize
				contractsPage.updateGui()
			}
		}
	}

	TableHeaders {
		id: contractsHeaders

		Component.onCompleted: {
			addHeader("name", qsTr("Contract"), false, false)
			addHeader("organization", qsTr("Organization"), false, false)
			addHeader("state", qsTr("State"), false, false)
			addHeader("period", qsTr("Period"), false, false)
			addHeader("answer", qsTr("Your answer"), false, false)
			addHeader("answered", qsTr("Answered"), false, false)
			contractsTable.headers = contractsHeaders
			// The name and the answer are the longest texts
			contractsTable.setColumnWidthPercent("name", 28)
			contractsTable.setColumnWidthPercent("organization", 16)
			contractsTable.setColumnWidthPercent("state", 10)
			contractsTable.setColumnWidthPercent("period", 18)
			contractsTable.setColumnWidthPercent("answer", 16)
		}
	}

	// The terms of a contract and the answer of the user
	Component {
		id: contractDialogComp

		Dialog {
			id: contractDialog

			// A row of the list (GetMyContracts)
			property var contract: null
			// The terms, read when the dialog opens
			property var terms: null

			readonly property bool canAccept: contractsPage.canAccept(contractDialog.contract)
			readonly property bool canRefuse: contractsPage.canRefuse(contractDialog.contract)

			width: Math.max(Style.sizeHintM, Math.min(ModalDialogManager.activeView.width - 100, Style.sizeHintXL))
			title: contractDialog.contract ? (contractDialog.contract.name || qsTr("Contract")) : qsTr("Contract")

			onStarted: {
				if (contractDialog.canAccept)
					addButton(Enums.yes, qsTr("Accept"), false, false, "primary")
				if (contractDialog.canRefuse)
					addButton(Enums.no, qsTr("Refuse"), false, false)
				addButton(Enums.cancel, qsTr("Close"), true)
				if (contractDialog.buttons && contractDialog.canRefuse)
					contractDialog.buttons.setButtonState(Enums.no, false)
				if (contractsPage.apiClient && contractDialog.contract) {
					contractsPage.apiClient.fetchMyContract(contractDialog.contract.id, function(terms, errorText) {
						if (!contractDialog)
							return
						contractDialog.terms = terms
						// The answer goes to the revision of the terms read, so it waits for them
						if (terms && contractDialog.buttons && contractDialog.canAccept)
							contractDialog.buttons.setButtonState(Enums.yes, true)
						if (!terms && errorText)
							PopupManager.addErrorMessage(errorText, true)
					})
				}
			}

			onFinished: {
				// The terms read now carry the revision the answer is given to
				var answered = contractDialog.contract
				if (contractDialog.terms && contractDialog.terms.revision !== undefined)
					answered = {"id": contractDialog.contract.id, "revision": contractDialog.terms.revision}
				if (buttonId === Enums.yes)
					contractsPage.answer(answered, true, "")
				else if (buttonId === Enums.no && contractDialog.contentItem)
					contractsPage.answer(answered, false, contractDialog.contentItem.reason)
			}

			contentComp: Component {
				Item {
					id: contractContent

					width: contractDialog.width
					height: Math.min(contentColumn.height + 2 * Style.marginXL, ModalDialogManager.activeView.height - 200)

					readonly property string reason: reasonInput.text

					onReasonChanged: {
						if (contractDialog.buttons && contractDialog.canRefuse)
							contractDialog.buttons.setButtonState(Enums.no, contractContent.reason.trim() !== "")
					}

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
								text: contractDialog.contract
									  ? qsTr("Organization: %1").arg(contractDialog.contract.organizationName || "") : ""
								font.pixelSize: Style.fontSizeM
								color: Style.textColor
							}

							BaseText {
								width: parent.width
								wrapMode: Text.WordWrap
								text: contractDialog.contract
									  ? ContractTexts.contractStateText(contractDialog.contract.state) + " · "
										+ ContractTexts.myContractAnswerText(contractDialog.contract)
									  : ""
								font.pixelSize: Style.fontSizeS
								color: Style.inactiveTextColor
							}

							BaseText {
								width: parent.width
								wrapMode: Text.WordWrap
								visible: contractDialog.contract !== null && contractDialog.contract.isAnswerAsked !== true
								text: qsTr("The contract gives its permissions without your acceptance; you may refuse it.")
								font.pixelSize: Style.fontSizeS
								color: Style.inactiveTextColor
							}

							BaseText {
								objectName: "ProfileContractDescription"
								width: parent.width
								wrapMode: Text.WordWrap
								visible: text !== ""
								text: contractDialog.terms ? (contractDialog.terms.description || "") : ""
								font.pixelSize: Style.fontSizeM
								color: Style.textColor
							}

							BaseText {
								objectName: "ProfileContractTerms"
								width: parent.width
								wrapMode: Text.WordWrap
								text: contractDialog.terms ? (contractDialog.terms.terms || qsTr("The contract has no terms text.")) : qsTr("Loading...")
								font.pixelSize: Style.fontSizeM
								color: Style.textColor
							}

							BaseText {
								width: parent.width
								wrapMode: Text.WordWrap
								visible: contractDialog.canRefuse
								text: qsTr("To refuse, give your reason:")
								font.pixelSize: Style.fontSizeS
								color: Style.inactiveTextColor
							}

							TextEditCustom {
								id: reasonInput
								objectName: "ProfileContractReason"
								width: parent.width
								height: 3 * Style.controlHeightS
								visible: contractDialog.canRefuse
								isDinamicHeight: false
							}
						}
					}
				}
			}
		}
	}
}
