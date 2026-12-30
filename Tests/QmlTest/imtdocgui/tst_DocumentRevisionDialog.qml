// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import QtTest 1.12
import Acf 1.0
import imtcontrols 1.0
import imtdocgui 1.0
import imtauthgui 1.0
import imtqmltest 1.0

/**
	The buttons of the revision dialog. The dialog manager sets the parameters of a dialog after its creation,
	so the dialog is opened as the collection views open it.
*/
TestCase {
	id: testCase
	name: "DocumentRevisionDialog"
	when: windowShown

	property bool previousIsSuperuser: false

	Component {
		id: dialogViewComp
		DialogManagerView {
			width: 1000
			height: 800
		}
	}

	Component {
		id: dialogComp
		DocumentRevisionDialog {
		}
	}

	function init() {
		GqlTestTransport.reset()
		previousIsSuperuser = AuthorizationController.userTokenProvider.isSuperuser
		// The superuser holds every permission: only isReadOnly takes the buttons away
		AuthorizationController.userTokenProvider.isSuperuser = true
	}

	function cleanup() {
		while (ModalDialogManager.count > 0)
			ModalDialogManager.closeDialog()
		AuthorizationController.userTokenProvider.isSuperuser = previousIsSuperuser
	}

	function findDialog(item) {
		if (item.revisionsPermissionPath !== undefined)
			return item
		for (let i = 0; i < item.children.length; i++) {
			let found = findDialog(item.children[i])
			if (found)
				return found
		}
		return null
	}

	function openButtonIds(isReadOnly) {
		let dialogView = createTemporaryObject(dialogViewComp, testCase.parent)
		ModalDialogManager.openDialog(dialogComp, {"collectionId": "Devices", "documentId": "d1", "revisionsPermissionPath": "/Devices/Revisions", "isReadOnly": isReadOnly})
		let dialog = null
		tryVerify(function() {
			dialog = findDialog(dialogView)
			return dialog !== null
		}, 3000, "The dialog opens")
		tryVerify(function() { return dialog.buttonsModel.count > 0 }, 3000, "The dialog has its buttons")
		compare(dialog.documentId, "d1")

		let result = []
		for (let i = 0; i < dialog.buttonsModel.count; i++)
			result.push(dialog.buttonsModel.get(i).id)
		return result
	}

	function test_readOnlyDocumentIsNotChanged() {
		compare(openButtonIds(true), [Enums.cancel])
	}

	function test_changeableDocumentGetsTheButtons() {
		compare(openButtonIds(false), [Enums.save, Enums.no, Enums.cancel])
	}
}
