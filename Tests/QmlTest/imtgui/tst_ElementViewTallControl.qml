// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import QtTest 1.12
import Acf 1.0
import imtgui 1.0

// A row beside a control taller than one line, like a multi-line field: the row grows with it, the name stays on its first line
TestCase {
	id: testCase

	name: "ElementViewTallControl"
	when: windowShown

	Component {
		id: rowComp

		ElementView {
			id: row

			property int controlItemHeight: 120

			width: 800
			name: "Notes"
			controlWidth: 400
			controlComp: Component {
				Rectangle {
					width: 400
					height: row.controlItemHeight
				}
			}
		}
	}

	function test_theRowGrowsWithATallControl() {
		const row = createTemporaryObject(rowComp, testCase.parent)
		verify(row !== null)
		tryVerify(function() { return row.controlItem !== null }, 1000)
		verify(!row.stacked, "The name and the control share the line")

		// The whole control is inside the row
		verify(row.contentHeight >= 120, "content height " + row.contentHeight)
		const control = row.controlItem.mapToItem(row, 0, 0)
		verify(control.y >= 0)
		verify(control.y + row.controlItem.height <= row.height, "The control ends inside the row")

		// The name is level with the first line of the control, not in the middle of it
		const name = row.children.length > 0 ? findName(row) : null
		verify(name !== null)
		const namePoint = name.mapToItem(row.controlItem, 0, 0)
		verify(namePoint.y < Style.controlHeightM, "The name is on the first line: " + namePoint.y)

		// A control of one line again: the row is as high as before
		row.controlItemHeight = Style.controlHeightM
		tryVerify(function() { return row.contentHeight < 120 }, 1000)
	}

	function findName(item) {
		if (item.text === "Notes" && item.font !== undefined)
			return item
		for (let i = 0; i < item.children.length; ++i) {
			let found = findName(item.children[i])
			if (found)
				return found
		}
		return null
	}
}
