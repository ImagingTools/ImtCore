// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import QtTest 1.12
import Acf 1.0
import imtcontrols 1.0
import imtauthgui 1.0

TestCase {
	id: testCase
	name: "ContractRoleSlotDialog"
	when: windowShown

	Component {
		id: clientComp
		QtObject {
		}
	}

	Component {
		id: dialogViewComp
		DialogManagerView {
			width: 1000
			height: 800
		}
	}

	Component {
		id: dialogComp
		ContractRoleSlotDialog {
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

	function okName(dialog) {
		for (let i = 0; i < dialog.buttonsModel.count; i++) {
			if (dialog.buttonsModel.get(i).id === Enums.ok)
				return dialog.buttonsModel.get(i).name
		}
		return ""
	}

	function openSlotDialog(dialogView, properties) {
		ModalDialogManager.openDialog(dialogComp, properties)
		let dialog = null
		tryVerify(function() {
			dialog = findItem(dialogView, function(item) { return item.initialMinCount !== undefined && item.buttonsModel !== undefined })
			return dialog !== null && dialog.contentItem !== null && dialog.buttonsModel.count > 0
		}, 3000, "The dialog opens")
		return dialog
	}

	readonly property var roles: [{"roleId": "supplier", "name": "Supplier"}, {"roleId": "customer", "name": "Customer"}]

	// A new slot is added by a button that says so; a slot of the type is saved
	function test_theButtonNamesTheAction() {
		const dialogView = createTemporaryObject(dialogViewComp, testCase.parent)
		let dialog = openSlotDialog(dialogView, {"roles": roles})
		compare(okName(dialog), "Add role")
		verify(!okEnabled(dialog), "No role is chosen yet")
		ModalDialogManager.closeDialog()

		dialog = openSlotDialog(dialogView, {"roles": roles, "initialRoleId": "supplier", "initialMinCount": 1, "initialMaxCount": 2})
		compare(okName(dialog), "Save")
		tryVerify(function() { return okEnabled(dialog) }, 3000)
	}

	// The most parties are not fewer than the least, or 0 for any number; the field says it
	function test_theMostAreNotFewerThanTheLeast() {
		const dialogView = createTemporaryObject(dialogViewComp, testCase.parent)
		const dialog = openSlotDialog(dialogView, {"roles": roles, "initialRoleId": "supplier", "initialMinCount": 2, "initialMaxCount": 1})
		const content = dialog.contentItem
		tryCompare(content, "minCount", 2)
		compare(content.maxCount, 1)
		verify(!content.countsValid)
		verify(!okEnabled(dialog), "The counts contradict each other")
		const maxField = findItem(dialogView, function(item) { return item.name === "At most" && item.description !== undefined })
		verify(maxField !== null)
		compare(maxField.description, "Not fewer than 2, or 0 for any number")

		maxField.value = 0
		tryVerify(function() { return okEnabled(dialog) }, 3000, "0 is any number")
		maxField.value = 3
		tryVerify(function() { return okEnabled(dialog) }, 3000)
		compare(maxField.description, "0: any number")
	}
}
