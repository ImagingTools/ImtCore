// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtauthgui 1.0

/**
 * ContractAnswerDialog
 *
 * The terms of a contract of the signed in user and its answer, from the list of its contracts or from a notification.
 * The contract is read by its ID, with its row of the list: the organization, the state and whether the answer is asked.
 * The user accepts a contract in force that asks for it, or one it refused; it refuses one with a reason.
 * The owner sends the answer (answerChosen), as the dialog closes with the choice.
 */
Dialog {
	id: answerDialog

	// ContractsApiClient
	property var apiClient: null
	property string contractId: ""
	// The row of the contract (fetchMyContracts), read again with the terms
	property var contract: null
	// The terms, read when the dialog opens
	property var terms: null
	property bool __readFailed: false

	readonly property bool canRefuse: answerDialog.terms !== null && answerDialog.__canRefuse(answerDialog.contract)

	// The answer to the revision of the terms read; a refusal gives its reason
	signal answerChosen(string contractId, int revision, bool isAccepted, string comment)

	width: Math.max(Style.sizeHintM, Math.min(ModalDialogManager.activeView.width - 2 * Style.marginXXL, Style.sizeHintXL))
	title: answerDialog.contract ? (answerDialog.contract.name || qsTr("Contract")) : qsTr("Contract")

	// A contract in force: the user accepts what asks for the acceptance, or what it refused before
	function __canAccept(contract) {
		return !!contract && (contract.state === "Signed" || contract.state === "Active") && contract.memberState !== "Accepted"
				&& (contract.isAnswerAsked === true || contract.memberState === "Declined")
	}

	function __canRefuse(contract) {
		return !!contract && (contract.state === "Signed" || contract.state === "Active") && contract.memberState !== "Declined"
	}

	// The answers appear with the terms they are given to
	function __addAnswerButtons() {
		var index = 0
		if (answerDialog.__canAccept(answerDialog.contract)) {
			answerDialog.insertButton(Enums.yes, qsTr("Accept"), true, index)
			answerDialog.setButtonVariant(Enums.yes, "primary")
			index++
		}
		if (answerDialog.canRefuse) {
			var hasReason = answerDialog.contentItem ? answerDialog.contentItem.reason.trim() !== "" : false
			answerDialog.insertButton(Enums.no, qsTr("Refuse"), hasReason, index)
		}
	}

	onStarted: {
		addButton(Enums.cancel, qsTr("Close"), true)
		if (!answerDialog.apiClient || answerDialog.contractId === "")
			return
		answerDialog.apiClient.fetchMyContract(answerDialog.contractId, function(data, errorText) {
			if (!answerDialog)
				return
			if (!data) {
				answerDialog.__readFailed = true
				if (errorText)
					PopupManager.addErrorMessage(errorText, true)
				return
			}
			if (data.myContract)
				answerDialog.contract = data.myContract
			answerDialog.terms = data.contract
			answerDialog.__addAnswerButtons()
		})
	}

	onFinished: {
		if (!answerDialog.terms)
			return
		var revision = answerDialog.terms.revision || 0
		if (buttonId === Enums.yes)
			answerDialog.answerChosen(answerDialog.contractId, revision, true, "")
		else if (buttonId === Enums.no && answerDialog.contentItem)
			answerDialog.answerChosen(answerDialog.contractId, revision, false, answerDialog.contentItem.reason)
	}

	contentComp: Component {
		Item {
			id: answerContent

			width: answerDialog.width
			height: Math.min(contentColumn.height + 2 * Style.marginXL, ModalDialogManager.activeView.height - 200)

			readonly property string reason: reasonInput.text

			onReasonChanged: {
				if (answerDialog.canRefuse)
					answerDialog.setButtonEnabled(Enums.no, answerContent.reason.trim() !== "")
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
						objectName: "ContractAnswerOrganization"
						width: parent.width
						wrapMode: Text.WordWrap
						visible: text !== ""
						text: answerDialog.contract ? qsTr("Organization: %1").arg(answerDialog.contract.organizationName || "") : ""
						font.pixelSize: Style.fontSizeM
						color: Style.textColor
					}

					BaseText {
						objectName: "ContractAnswerState"
						width: parent.width
						wrapMode: Text.WordWrap
						visible: text !== ""
						text: answerDialog.contract
							  ? ContractTexts.contractStateText(answerDialog.contract.state) + " · " + ContractTexts.myContractAnswerText(answerDialog.contract)
							  : ""
						font.pixelSize: Style.fontSizeS
						color: Style.inactiveTextColor
					}

					// The reason the user gave with its refusal
					BaseText {
						objectName: "ContractAnswerComment"
						width: parent.width
						wrapMode: Text.WordWrap
						visible: text !== ""
						text: answerDialog.contract && answerDialog.contract.memberState === "Declined" && answerDialog.contract.answerComment
							  ? qsTr("Your reason: %1").arg(answerDialog.contract.answerComment)
							  : ""
						font.pixelSize: Style.fontSizeS
						color: Style.textColor
					}

					BaseText {
						width: parent.width
						wrapMode: Text.WordWrap
						visible: answerDialog.contract !== null && answerDialog.contract.isAnswerAsked !== true
						text: qsTr("The contract gives its permissions without your acceptance; you may refuse it.")
						font.pixelSize: Style.fontSizeS
						color: Style.inactiveTextColor
					}

					BaseText {
						objectName: "ContractAnswerDescription"
						width: parent.width
						wrapMode: Text.WordWrap
						visible: text !== ""
						text: answerDialog.terms ? (answerDialog.terms.description || "") : ""
						font.pixelSize: Style.fontSizeM
						color: Style.textColor
					}

					BaseText {
						objectName: "ContractAnswerTerms"
						width: parent.width
						wrapMode: Text.WordWrap
						text: answerDialog.terms
							  ? (answerDialog.terms.terms || qsTr("The contract has no terms text."))
							  : (answerDialog.__readFailed ? qsTr("The contract could not be read.") : qsTr("Loading..."))
						font.pixelSize: Style.fontSizeM
						color: Style.textColor
					}

					BaseText {
						width: parent.width
						wrapMode: Text.WordWrap
						visible: answerDialog.canRefuse
						text: qsTr("To refuse, give your reason:")
						font.pixelSize: Style.fontSizeS
						color: Style.inactiveTextColor
					}

					TextEditCustom {
						id: reasonInput
						objectName: "ContractAnswerReason"
						width: parent.width
						height: 3 * Style.controlHeightS
						visible: answerDialog.canRefuse
						isDinamicHeight: false
					}
				}
			}
		}
	}
}
