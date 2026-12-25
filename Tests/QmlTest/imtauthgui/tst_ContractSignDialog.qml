// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import QtTest 1.12
import Acf 1.0
import imtcontrols 1.0
import imtgui 1.0
import imtauthgui 1.0

TestCase {
	id: testCase
	name: "ContractSignDialog"
	when: windowShown

	Component {
		id: dialogViewComp
		DialogManagerView {
			width: 1000
			height: 800
		}
	}

	Component {
		id: dialogComp
		ContractSignDialog {
		}
	}

	// The body of a dialog is made by its decorator, which the test application has no style for
	property var previousDialogDecorator: null
	property var previousButtonDecorator: null

	Component {
		id: dialogDecoratorComp
		DialogDecorator {
		}
	}

	Component {
		id: buttonDecoratorComp
		ButtonDecorator {
		}
	}

	function initTestCase() {
		previousDialogDecorator = Style.dialogDecorator
		previousButtonDecorator = Style.buttonDecorator
		Style.dialogDecorator = dialogDecoratorComp
		Style.buttonDecorator = buttonDecoratorComp
	}

	function cleanupTestCase() {
		Style.dialogDecorator = previousDialogDecorator
		Style.buttonDecorator = previousButtonDecorator
	}

	function cleanup() {
		while (ModalDialogManager.count > 0)
			ModalDialogManager.closeDialog()
	}

	function findItem(item, check) {
		if (check(item))
			return item
		for (let i = 0; i < item.children.length; ++i) {
			let found = findItem(item.children[i], check)
			if (found)
				return found
		}
		return null
	}

	function okEnabled(dialog) {
		for (let i = 0; i < dialog.buttonsModel.count; i++) {
			if (dialog.buttonsModel.get(i).id === Enums.ok)
				return dialog.buttonsModel.get(i).enabled
		}
		return false
	}

	function openDialog(parameters) {
		const dialogView = createTemporaryObject(dialogViewComp, testCase.parent)
		ModalDialogManager.openDialog(dialogComp, parameters)
		let dialog = null
		tryVerify(function() {
			dialog = ModalDialogManager.topItem
			return dialog !== null && dialog.contentItem !== null && dialog.buttonsModel.count > 0
		}, 3000, "The dialog opens")
		return {"view": dialogView, "dialog": dialog}
	}

	function okName(dialog) {
		for (let i = 0; i < dialog.buttonsModel.count; i++) {
			if (dialog.buttonsModel.get(i).id === Enums.ok)
				return dialog.buttonsModel.get(i).name
		}
		return ""
	}

	function okVariant(dialog) {
		for (let i = 0; i < dialog.buttonsModel.count; i++) {
			if (dialog.buttonsModel.get(i).id === Enums.ok)
				return dialog.buttonsModel.get(i).variant
		}
		return ""
	}

	// The button names the revision; the signature goes only with the position of the signer
	function test_theSignatureTakesThePosition() {
		const ctx = openDialog({"revision": 4, "tenantName": "North Wind"})
		compare(okName(ctx.dialog), "Sign revision 4")
		verify(!okEnabled(ctx.dialog), "No position yet")

		const note = findItem(ctx.view, function(item) { return item.objectName === "SignExplanation" })
		verify(note !== null && note.visible)
		verify(note.text.indexOf("revision 4") >= 0, note.text)
		verify(note.text.indexOf("North Wind") >= 0, note.text)

		const position = findItem(ctx.view, function(item) { return item.objectName === "SignPosition" })
		position.text = "   "
		compare(ctx.dialog.contentItem.position, "")
		verify(!okEnabled(ctx.dialog), "Spaces are no position")

		position.text = "Director "
		compare(ctx.dialog.contentItem.position, "Director")
		verify(okEnabled(ctx.dialog))
	}
}
