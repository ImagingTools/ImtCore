// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import QtTest 1.3
import com.imtcore.imtqml 1.0
import imtcontrols 1.0
import imtgui 1.0

Item {
	id: testRoot
	width: 800
	height: 600

	DialogManagerView {
		anchors.fill: parent
	}

	QtObject {
		id: handler

		property bool canManage: true
		property bool canEdit: true
		property bool canDelete: true
		property var calls: []

		function openEdit(itemId, itemTitle, itemDescription){
			handler.calls.push(["edit", itemId, itemTitle, itemDescription])
		}

		function confirmRemoveItems(ids, itemTitle){
			handler.calls.push(["delete", ids.join(), itemTitle])
		}
	}

	Component {
		id: rowComp

		SimpleCollectionItemDelegateBase {
			property int index: 0

			width: 700
			itemId: "t1"
			itemTitle: "Urgent"
			itemDescription: "Do it first"
			actionHandler: handler
		}
	}

	TestCase {
		name: "SimpleCollectionItemDelegateBase"
		when: windowShown

		function cleanup(){
			while (ModalDialogManager.count > 0)
				ModalDialogManager.closeDialog()
		}

		function findButton(item){
			for (let i = 0; i < item.children.length; i++){
				let child = item.children[i]
				if (child.tooltipText === "Actions" && child.clicked)
					return child
				let found = findButton(child)
				if (found)
					return found
			}
			return null
		}

		function runMenuCommand(commandId){
			handler.calls = []
			let row = createTemporaryObject(rowComp, testRoot)
			let button = findButton(row)
			verify(button, "the row has the actions button")
			button.clicked()
			tryCompare(ModalDialogManager, "count", 1)
			tryVerify(function(){ return ModalDialogManager.topItem })
			ModalDialogManager.topItem.finished(commandId, 0)
			tryCompare(ModalDialogManager, "count", 0)
		}

		function test_editOfTheMenuReachesTheHandler(){
			runMenuCommand("Edit")
			compare(handler.calls, [["edit", "t1", "Urgent", "Do it first"]])
		}

		function test_deleteOfTheMenuReachesTheHandler(){
			runMenuCommand("Delete")
			compare(handler.calls, [["delete", "t1", "Urgent"]])
		}

		function test_closedMenuDoesNothing(){
			runMenuCommand("")
			compare(handler.calls.length, 0)
		}
	}
}
