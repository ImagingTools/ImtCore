// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.15
import QtTest 1.15
import com.imtcore.imtqml 1.0
import imtcontrols 1.0

/// The arrow keys and Enter choose an item of a menu, whatever its model is
Item {
	id: root
	width: 400
	height: 400

	ListModel {
		id: listModel
	}

	TreeItemModel {
		id: treeModel
	}

	Component {
		id: menuComp

		PopupMenuDialog {
			decorator: Component {
				Item {
					property real contentY: 0

					function contentYCorrection(down) {}
				}
			}
		}
	}

	SignalSpy {
		id: finishedSpy
		signalName: "finished"
	}

	TestCase {
		name: "PopupMenuDialog"
		when: windowShown

		readonly property var items: [
			{"id": "First", "name": "First", "isEnabled": true},
			{"id": "", "name": "", "isEnabled": true},
			{"id": "Disabled", "name": "Disabled", "isEnabled": false},
			{"id": "Last", "name": "Last", "isEnabled": true}
		]

		function initTestCase() {
			listModel.clear()
			for (let i = 0; i < items.length; i++) {
				listModel.append(items[i])
				let index = treeModel.insertNewItem()
				treeModel.setData("id", items[i].id, index)
				treeModel.setData("name", items[i].name, index)
				treeModel.setData("isEnabled", items[i].isEnabled, index)
			}
		}

		function test_arrowsAndEnter_data() {
			return [
				{tag: "ListModel", menuModel: listModel},
				{tag: "TreeItemModel", menuModel: treeModel}
			]
		}

		function test_arrowsAndEnter(data) {
			let menu = createTemporaryObject(menuComp, root, {"model": data.menuModel})
			verify(menu)
			finishedSpy.target = menu
			finishedSpy.clear()

			menu.onKeyboardDown()
			compare(menu.selectedIndex, 0)

			// The separator and the disabled item are passed over
			menu.onKeyboardDown()
			compare(menu.selectedIndex, 3)
			menu.onKeyboardDown()
			compare(menu.selectedIndex, 3)
			menu.onKeyboardUp()
			compare(menu.selectedIndex, 0)
			menu.onKeyboardUp()
			compare(menu.selectedIndex, 0)
			menu.onKeyboardDown()

			menu.onReturn()
			compare(finishedSpy.count, 1)
			compare(finishedSpy.signalArguments[0][0], "Last")
			compare(finishedSpy.signalArguments[0][1], 3)
		}
	}
}
