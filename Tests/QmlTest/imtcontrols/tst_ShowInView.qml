// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.15
import QtTest 1.15
import com.imtcore.imtqml 1.0
import imtcontrols 1.0

/// What the keyboard goes to outside of the visible part of a page is scrolled into it
Item {
	id: root
	width: 300
	height: 200

	Flickable {
		id: form
		anchors.fill: parent
		contentHeight: column.height

		Column {
			id: column
			width: parent.width
			spacing: 60

			Repeater {
				model: 10

				delegate: CustomTextField {
					objectName: "Field" + index
					width: 200
				}
			}

			Button {
				id: lastButton
				width: 100
				height: 30
				text: "Save"
			}
		}
	}

	Flickable {
		id: tablePage
		anchors.fill: parent
		contentHeight: table.height
		visible: false

		Table {
			id: table
			width: parent.width
			height: contentHeight + headerHeight
		}
	}

	TableHeaders {
		id: headers

		Component.onCompleted: {
			addHeader("name", "Name", false, false)
			table.headers = headers
		}
	}

	TestCase {
		name: "ShowInView"
		when: windowShown

		function isInView(item, page) {
			let top = item.mapToItem(page, 0, 0).y
			return top >= 0 && top + item.height <= page.height
		}

		function test_rowSelectedByTheKeyboard() {
			let rows = []
			for (let i = 0; i < 30; i++) {
				rows.push({id: String(i), name: "Row " + i})
			}
			form.visible = false
			tablePage.visible = true
			table.elements = rows
			tryVerify(function() { return table.height > 2 * tablePage.height })
			// The rows are made after the layout
			tryVerify(function() { return table.elementsList.itemAtIndex(rows.length - 1) !== null })

			table.forceActiveFocus()
			for (let k = 0; k < 20; k++) {
				keyClick(Qt.Key_Down)
				let row = table.elementsList.itemAtIndex(k)
				verify(isInView(row, tablePage), "row " + k)
			}
			verify(tablePage.contentY > 0)

			tablePage.visible = false
			form.visible = true
		}

		function test_focusIsVisible() {
			let first = findChild(column, "Field0")
			first.forceActiveFocus()
			compare(form.contentY, 0)

			for (let i = 1; i < 10; i++) {
				keyClick(Qt.Key_Tab)
				let field = findChild(column, "Field" + i)
				verify(field.activeFocus)
				verify(isInView(field, form), field.objectName)
			}

			keyClick(Qt.Key_Tab)
			verify(lastButton.activeFocus)
			verify(isInView(lastButton, form))

			first.forceActiveFocus()
			verify(isInView(first, form))
		}
	}
}
