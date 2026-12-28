// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import QtTest 1.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0
import imtdocgui 1.0

/// The question before a deletion names the item and tells what the deletion means
TestCase {
	id: testCase

	name: "SimpleCollectionPageRemoval"
	when: windowShown

	property var removedIds: []

	QtObject {
		id: permissions

		function hasAnyPermission(ids){
			return true
		}
	}

	Component {
		id: dialogViewComp

		DialogManagerView {
			anchors.fill: parent
		}
	}

	Component {
		id: pageComp

		SimpleCollectionPage {
			width: 1200
			height: 400
			entityName: "Role"
			entityNamePlural: "Roles"
			columnIds: ["title"]
			columnNames: ["Name"]
			stateManager: permissions
			deleteNote: "Members lose its permissions."
			listModel: [{"id": "1", "title": "Sales"}, {"id": "2", "title": "Production"}]

			function removeItems(ids){
				testCase.removedIds = ids
			}
		}
	}

	function cleanup(){
		while (ModalDialogManager.count > 0){
			ModalDialogManager.closeDialog()
		}
	}

	function test_theQuestionNamesTheItem_data(){
		return [
			{tag: "one", ids: ["1"], title: "Delete Role", text: "\"Sales\""},
			{tag: "several", ids: ["1", "2"], title: "Delete Roles", text: "2 selected"}
		]
	}

	function test_theQuestionNamesTheItem(data){
		testCase.removedIds = []
		ModalDialogManager.activeView = createTemporaryObject(dialogViewComp, testCase)
		let page = createTemporaryObject(pageComp, testCase)
		tryVerify(function(){ return page.selectionManager !== null })
		page.selectionManager.selectMultiple(data.ids)

		page.confirmRemoveItems(data.ids, page.selectedItemTitle())
		tryVerify(function(){ return ModalDialogManager.topItem !== null })
		let dialog = ModalDialogManager.topItem
		compare(dialog.title, data.title)
		verify(dialog.message.indexOf(data.text) >= 0, dialog.message)
		verify(dialog.message.indexOf("Members lose its permissions.") > 0, dialog.message)

		dialog.finished(Enums.yes)
		compare(testCase.removedIds, data.ids)
	}
}
