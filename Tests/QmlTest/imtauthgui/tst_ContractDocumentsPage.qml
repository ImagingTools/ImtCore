// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import QtTest 1.12
import Acf 1.0
import imtcontrols 1.0
import imtauthgui 1.0

TestCase {
	id: testCase
	name: "ContractDocumentsPage"
	when: windowShown

	// The contract editor as the page reads it: the attachments are counted, not sent
	Component {
		id: editorComp
		QtObject {
			property var contract: ({"state": "Draft", "signedAt": ""})
			property var privateInfo: null
			property bool canEdit: true
			property bool isBusy: false
			property bool isInitiator: true
			property string contractState: "Draft"
			property string tenantId: "org"
			property var myParty: ({"tenantId": "org"})
			property var attached: []
			function attachments() { return [] }
			function partyName(tenantId) { return tenantId }
			function downloadDocument(id) {}
			function attachDocument(fileName, mimeType, data, isInternal, replacesId) {
				attached = attached.concat([{"fileName": fileName, "isInternal": isInternal, "replacesId": replacesId}])
			}
		}
	}

	Component {
		id: pageComp
		ContractDocumentsPage {
			width: 800
			height: 600
		}
	}

	Component {
		id: dialogViewComp
		DialogTestView {}
	}

	function cleanup() {
		while (ModalDialogManager.count > 0)
			ModalDialogManager.closeDialog()
	}

	// A shared file of the terms says that the parties are asked again; No attaches nothing
	function test_aFileOfTheTermsIsConfirmed() {
		createTemporaryObject(dialogViewComp, testCase.parent)
		const editor = createTemporaryObject(editorComp, testCase)
		const page = createTemporaryObject(pageComp, testCase, {"editor": editor})
		page.__isInternal = false
		page.__replacesId = "a1"
		page.attachChosenFile("terms_v5.pdf", "application/pdf", "")
		tryVerify(function() { return ModalDialogManager.topItem !== null }, 3000, "The question is asked")
		verify(ModalDialogManager.topItem.message.indexOf("terms_v5.pdf") >= 0, ModalDialogManager.topItem.message)
		ModalDialogManager.topItem.finished(Enums.no)
		compare(editor.attached.length, 0)

		page.attachChosenFile("terms_v5.pdf", "application/pdf", "")
		tryVerify(function() { return ModalDialogManager.topItem !== null }, 3000)
		ModalDialogManager.topItem.finished(Enums.yes)
		compare(editor.attached.length, 1)
		compare(editor.attached[0].replacesId, "a1")
	}

	// An internal file, and a shared one after the conclusion, change no terms and go at once
	function test_otherFilesGoAtOnce() {
		createTemporaryObject(dialogViewComp, testCase.parent)
		const editor = createTemporaryObject(editorComp, testCase)
		const page = createTemporaryObject(pageComp, testCase, {"editor": editor})
		page.__isInternal = true
		page.__replacesId = ""
		page.attachChosenFile("notes.txt", "text/plain", "")
		compare(editor.attached.length, 1)

		editor.contract = {"state": "Active", "signedAt": "2026-12-01T00:00:00Z"}
		page.__isInternal = false
		page.attachChosenFile("report.pdf", "application/pdf", "")
		compare(editor.attached.length, 2)
		compare(ModalDialogManager.count, 0)
	}
}
