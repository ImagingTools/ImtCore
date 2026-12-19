// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0

/**
 * ContractAnswerSender
 *
 * Sends the answer of the signed in user to one of its contracts, chosen in a ContractAnswerDialog. It lives with the
 * owner of the dialog, so the answer outlives the dialog closed by the choice.
 */
QtObject {
	id: answerSender

	// ContractsApiClient
	property var apiClient: null
	// An answer is being sent: the next waits for it
	property bool busy: false

	// After every answer, also a failed one: the owner reads its lists again
	signal answerFinished()

	// A refusal gives its reason; the answer goes to the revision of the terms read
	function send(contractId, revision, isAccepted, comment) {
		if (!answerSender.apiClient || answerSender.busy || contractId === "")
			return
		if (!isAccepted && comment.trim() === "")
			return
		answerSender.busy = true
		answerSender.apiClient.answerMyContract(contractId, revision, isAccepted, isAccepted ? "" : comment.trim(), function(result, errorText) {
			if (!answerSender)
				return
			answerSender.busy = false
			if (!result)
				PopupManager.addErrorMessage(errorText || qsTr("The answer was not sent"), true)
			else
				PopupManager.addInfoMessage(isAccepted ? qsTr("You accepted the contract") : qsTr("You refused the contract"), true)
			answerSender.answerFinished()
		})
	}
}
