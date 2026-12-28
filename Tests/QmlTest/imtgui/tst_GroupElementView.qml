// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import QtTest 1.3
import imtgui 1.0

Item {
	id: root
	width: 600
	height: 300

	GroupElementView {
		id: group
		width: root.width

		Item {
			id: firstRow
			height: 40
			visible: false
		}

		Item {
			id: secondRow
			height: 30
			visible: false
		}
	}

	TestCase {
		name: "GroupElementView"
		when: windowShown

		function init(){
			firstRow.visible = false
			secondRow.visible = false
			tryCompare(group, "height", 0)
		}

		function test_groupWithoutVisibleRowsTakesNoPlace(){
			compare(group.height, 0)
		}

		function test_groupAppearsWithItsFirstRow(){
			firstRow.visible = true
			tryCompare(group, "height", 42)

			secondRow.visible = true
			tryVerify(function(){ return group.height >= 72 })

			firstRow.visible = false
			tryCompare(group, "height", 32)
		}
	}
}
