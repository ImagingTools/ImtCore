// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.15
import QtQuick.Window 2.15
import QtTest 1.15
import Acf 1.0
import imtcolgui 1.0

/// The arrow keys between the filter, the found items and the selected ones
Item {
	id: root
	width: 400
	height: 500

	Component {
		id: popupComp

		FilterableSelectPopup {
			width: 300
			showSelectedGroup: true
			preselectedIds: ["viewer"]
			dataProvider: ArrayFilterableSelectDataProvider {
				multiSelect: true
				sourceItems: [{"id": "operator", "title": "Operator"}, {"id": "viewer", "title": "Viewer"}]
			}
		}
	}

	TestCase {
		name: "FilterableSelectPopupKeyboard"
		when: windowShown

		// "Clear all" lies between the filter and the list: Down and Space after a typed name dropped the whole selection
		function test_downFromTheFilterGoesToTheFoundItems() {
			let popup = createTemporaryObject(popupComp, root)
			popup.started()
			tryCompare(popup.dataProvider.items, "length", 2)
			tryCompare(popup.__internal, "selectedItemsCount", 1)
			// The popup starts on the selected item, a typed text leaves it
			compare(popup.focusedIndex, 1)
			tryVerify(function(){ return root.Window.activeFocusItem && root.Window.activeFocusItem.objectName === "TextInput" })
			keyClick("e")
			compare(popup.focusedIndex, -1)

			keyClick(Qt.Key_Down)
			compare(popup.__internal.clearAllFocused, false)
			compare(popup.focusedIndex, 0)
			keyClick(Qt.Key_Space)
			compare(popup.dataProvider.getSelectedItems().length, 2)

			keyClick(Qt.Key_Up)
			compare(popup.__internal.selectedFocusedIndex, 1)
			keyClick(Qt.Key_Up)
			keyClick(Qt.Key_Up)
			compare(popup.__internal.clearAllFocused, true)
		}
	}
}
