// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.15
import QtTest 1.15
import imtcontrols 1.0

/// Links and hand-drawn buttons: reached with Tab and Shift+Tab, pressed with Enter and Space
Item {
	id: root
	width: 400
	height: 200

	property int areaClicks: 0
	property int linkClicks: 0

	Column {
		spacing: 20

		CustomTextField {
			id: field
			width: 200
		}

		Rectangle {
			width: 100
			height: 30

			ClickArea {
				id: area
				anchors.fill: parent
				onClicked: root.areaClicks++
			}
		}

		Item {
			id: framed
			width: 100
			height: 30

			FocusRing {
				id: ring
				active: framed.activeFocus
			}
		}

		LinkButton {
			id: link
			text: "Add a row"
			onClicked: root.linkClicks++
		}

		LinkButton {
			id: longLink
			text: "A long name that does not fit into the place it has"
			maximumWidth: 60
		}
	}

	TestCase {
		name: "ClickArea"
		when: windowShown

		function init() {
			root.areaClicks = 0
			root.linkClicks = 0
			area.enabled = true
			link.enabled = true
			field.forceActiveFocus()
		}

		// The frame helps those who move with the keyboard; a click and an opened page show none
		function test_frameOnlyForKeyboard() {
			mouseClick(field)
			framed.forceActiveFocus()
			verify(framed.activeFocus)
			verify(!ring.visible)

			field.forceActiveFocus()
			keyClick(Qt.Key_Tab)
			framed.forceActiveFocus()
			verify(ring.visible)

			mousePress(area)
			mouseRelease(area)
			framed.forceActiveFocus()
			verify(!ring.visible)
		}

		function test_tabOrder() {
			keyClick(Qt.Key_Tab)
			verify(area.activeFocus)
			keyClick(Qt.Key_Tab)
			verify(link.activeFocus)
			keyClick(Qt.Key_Backtab, Qt.ShiftModifier)
			verify(area.activeFocus)
		}

		function test_disabledIsSkipped() {
			area.enabled = false
			keyClick(Qt.Key_Tab)
			verify(link.activeFocus)
		}

		function test_keysClick() {
			area.forceActiveFocus()
			keyClick(Qt.Key_Return)
			keyClick(Qt.Key_Space)
			compare(root.areaClicks, 2)

			link.forceActiveFocus()
			keyClick(Qt.Key_Enter)
			keyClick(Qt.Key_Space)
			compare(root.linkClicks, 2)
		}

		function test_mouseClick() {
			mouseClick(area)
			compare(root.areaClicks, 1)
			mouseClick(link)
			compare(root.linkClicks, 1)
		}

		function test_longLinkIsCut() {
			verify(link.width > 0)
			compare(longLink.width, 60)
		}
	}
}
