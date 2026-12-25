// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import QtTest 1.12
import Acf 1.0
import imtcontrols 1.0
import imtgui 1.0
import imtauthgui 1.0

TestCase {
	id: testCase
	name: "ChangePasswordDialog"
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
		ChangePasswordDialog {
			okText: "Reset password"
			note: "The password changes at once."
			currentPasswordInputVisible: false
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

	// The dialog confirms with Save
	function okName(dialog) {
		for (let i = 0; i < dialog.buttonsModel.count; i++) {
			if (dialog.buttonsModel.get(i).id === Enums.save)
				return dialog.buttonsModel.get(i).name
		}
		return ""
	}

	function okVariant(dialog) {
		for (let i = 0; i < dialog.buttonsModel.count; i++) {
			if (dialog.buttonsModel.get(i).id === Enums.save)
				return dialog.buttonsModel.get(i).variant
		}
		return ""
	}

	// The reset names itself on its button and says what it does
	function test_theResetSaysWhatItDoes() {
		const ctx = openDialog({})
		compare(okName(ctx.dialog), "Reset password")
		compare(okVariant(ctx.dialog), "primary")
		const note = findItem(ctx.view, function(item) { return item.objectName === "PasswordNote" })
		verify(note !== null && note.visible)
		compare(note.text, "The password changes at once.")
	}
}
