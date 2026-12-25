// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import QtTest 1.12
import Acf 1.0
import imtcontrols 1.0
import imtgui 1.0
import imtauthgui 1.0

TestCase {
	id: testCase
	name: "ContractReasonDialog"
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
		ContractReasonDialog {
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

	// A notice says when the organization leaves; leaving at once asks for the reason and says what it does
	function test_theNoticeSaysWhenTheOrganizationLeaves() {
		const ctx = openDialog({"message": "Later", "immediateMessage": "At once", "okText": "Send notice", "okVariant": "danger",
			"isReasonRequired": false, "showImmediate": true, "regularChoiceText": "In 30 days"})
		compare(okName(ctx.dialog), "Send notice")
		compare(okVariant(ctx.dialog), "danger", "A notice is not taken back")
		verify(okEnabled(ctx.dialog), "The regular notice needs no reason")

		const consequence = findItem(ctx.view, function(item) { return item.objectName === "ReasonConsequence" })
		compare(consequence.text, "Later")

		const immediate = findItem(ctx.view, function(item) { return item.objectName === "NoticeImmediateChoice" })
		verify(immediate !== null, "The choice of when is shown")
		ctx.dialog.contentItem.isImmediate = true
		compare(consequence.text, "At once")
		verify(!okEnabled(ctx.dialog), "Leaving at once takes the breach as the reason")

		const reason = findItem(ctx.view, function(item) { return item.objectName === "ReasonInput" })
		verify(reason.isRequired)
		reason.text = "Two deliveries failed"
		verify(okEnabled(ctx.dialog))
		verify(ctx.dialog.contentItem.isImmediate)
	}

	// A refusal has no choice of when
	function test_aRefusalTakesAReason() {
		const ctx = openDialog({"message": "The organization does not conclude the contract.", "okText": "Decline", "isReasonRequired": true})
		const when = findItem(ctx.view, function(item) { return item.objectName === "NoticeWhen" })
		verify(when !== null && !when.visible)
		verify(!okEnabled(ctx.dialog))
		findItem(ctx.view, function(item) { return item.objectName === "ReasonInput" }).text = "Too expensive"
		verify(okEnabled(ctx.dialog))
	}
}
