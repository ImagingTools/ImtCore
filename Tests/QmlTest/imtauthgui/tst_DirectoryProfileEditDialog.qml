// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import QtTest 1.12
import Acf 1.0
import imtcontrols 1.0
import imtgui 1.0
import imtauthgui 1.0

TestCase {
	id: testCase
	name: "DirectoryProfileEditDialog"
	when: windowShown

	Component {
		id: clientComp
		QtObject {
			property var partyRoles: []
			property var saved: []
			signal directoryProfileSaved()
			signal commandFailed(string command, string errorMessage)
			function setDirectoryProfile(tenantId, profile) {
				saved = saved.concat([profile])
			}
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
		DirectoryProfileEditDialog {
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

	function openProfile() {
		const client = createTemporaryObject(clientComp, testCase)
		const ctx = openDialog({"tenantId": "org", "contractsApiClient": client,
			"profile": {"description": "Pumps", "industry": "", "country": "", "website": "https://north.example", "offeredRoleIds": []}})
		ctx.client = client
		return ctx
	}

	// A website that is no address is not sent; the field says why
	function test_aWrongWebsiteIsNotSaved() {
		const ctx = openProfile()
		compare(okName(ctx.dialog), "Save profile")
		const website = findItem(ctx.view, function(item) { return item.objectName === "ProfileWebsite" })
		website.text = "nw-veter"
		ctx.dialog.finished(Enums.save)
		compare(ctx.client.saved.length, 0, "Nothing goes to the server")
		verify(website.errorShown, "The field shows the error")
		compare(ModalDialogManager.topItem, ctx.dialog, "The dialog stays")

		website.text = "nw-veter.ru"
		ctx.dialog.finished(Enums.save)
		compare(ctx.client.saved.length, 1)
		compare(ctx.client.saved[0].website, "https://nw-veter.ru")
	}

	// About runs over several lines; a text the server does not take is refused, not cut
	function test_aboutHasSeveralLinesAndALimit() {
		const ctx = openProfile()
		const about = findItem(ctx.view, function(item) { return item.objectName === "ProfileAbout" })
		const edit = findItem(ctx.view, function(item) { return item.objectName === "ProfileAboutText" })
		verify(edit !== null)
		compare(edit.text, "Pumps", "The saved text is shown")
		verify(edit.height > 2 * Style.controlHeightM, "Several lines are seen")

		edit.text = "a".repeat(2001)
		compare(about.description, "Too long: 2001 of 2000")
		ctx.dialog.finished(Enums.save)
		compare(ctx.client.saved.length, 0, "Too long, not sent")
		compare(edit.text.length, 2001, "The text is not cut")

		edit.text = "Pumps\nand service\n"
		ctx.dialog.finished(Enums.save)
		compare(ctx.client.saved.length, 1)
		compare(ctx.client.saved[0].description, "Pumps\nand service")
	}

	// About shows how much is left; Cancel asks before the changes are dropped
	function test_cancelAsksAboutTheChanges() {
		const ctx = openProfile()
		const about = findItem(ctx.view, function(item) { return item.objectName === "ProfileAbout" })
		compare(about.description, "5 of 2000")
		verify(!ctx.dialog.contentItem.isChanged())

		about.text = "Pumps and service"
		verify(ctx.dialog.contentItem.isChanged())
		ctx.dialog.finished(Enums.cancel)
		tryVerify(function() { return ModalDialogManager.topItem !== ctx.dialog }, 3000, "The question is asked")
		ModalDialogManager.topItem.finished(Enums.no)
		tryCompare(ModalDialogManager, "count", 1, 3000, "No keeps the changes")

		ctx.dialog.finished(Enums.cancel)
		tryCompare(ModalDialogManager, "count", 2, 3000, "The question is asked again")
		ModalDialogManager.topItem.finished(Enums.yes)
		tryCompare(ModalDialogManager, "count", 0, 3000)
	}
}
