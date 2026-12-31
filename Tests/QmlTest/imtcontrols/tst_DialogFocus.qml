// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.15
import QtTest 1.15
import Acf 1.0
import imtcontrols 1.0
import imtqmltest 1.0

/// The keyboard focus and the dialogs: a dialog takes it from the page, Tab stays inside, a closed dialog gives it back
Item {
	id: root
	width: 800
	height: 600

	Column {
		CustomTextField {
			id: opener
			width: 200
		}

		CustomTextField {
			id: neighbor
			width: 200
		}
	}

	Item {
		id: page
		width: 100
		height: 100
	}

	MouseArea {
		id: areaBelow
		property int doubleClicks: 0
		property int clicks: 0
		anchors.fill: parent
		z: -1
		onClicked: areaBelow.clicks++
		onDoubleClicked: areaBelow.doubleClicks++
	}

	DialogManagerView {
		id: dialogView
		anchors.fill: parent
	}

	Component {
		id: dialogComp

		FocusScope {
			property Item root: null
			property string uuid: ""
			property bool centered: true
			property alias first: firstField
			property alias second: secondField
			width: 300
			height: 200

			Column {
				CustomTextField {
					id: firstField
					width: 200
				}

				CustomTextField {
					id: secondField
					width: 200
				}
			}
		}
	}

	Component {
		id: passingComp

		Item {
			property Item root: null
			property string uuid: ""
			property bool centered: true
			width: 200
			height: 100

			MouseArea {
				anchors.fill: parent
				propagateComposedEvents: true
			}
		}
	}

	Component {
		id: answerComp

		Item {
			property Item root: null
			property string uuid: ""
			property bool centered: true
			width: 200
			height: 100

			MouseArea {
				anchors.fill: parent
				onClicked: ModalDialogManager.closeDialog()
			}
		}
	}

	// As CustomTooltip: it takes no presses, and the background is hidden after it is opened
	Component {
		id: tooltipComp

		Item {
			property Item root: null
			property string uuid: ""
			property bool centered: false
			property bool forceFocus: false
			width: 50
			height: 20
		}
	}

	Component {
		id: popupComp

		Item {
			property Item root: null
			property string uuid: ""
			property bool centered: false
			property bool forceFocus: false
			width: 100
			height: 100
		}
	}

	TestCase {
		name: "DialogFocus"
		when: windowShown

		function init() {
			page.visible = true
			opener.forceActiveFocus()
			verify(opener.activeFocus)
		}

		function cleanup() {
			while (ModalDialogManager.count > 0) {
				ModalDialogManager.closeDialog()
			}
		}

		// The dialogs of the test before were closed at the same place a moment ago
		function waitForNextClick() {
			wait(Qt.styleHints.mouseDoubleClickInterval + 50)
		}

		function open(comp) {
			let count = ModalDialogManager.count
			ModalDialogManager.openDialog(comp, {})
			compare(ModalDialogManager.count, count + 1)
			return ModalDialogManager.topItem
		}

		function test_tabStaysInTheDialog() {
			let dialog = open(dialogComp)
			verify(!opener.activeFocus)

			keyClick(Qt.Key_Tab)
			verify(dialog.first.activeFocus)
			keyClick(Qt.Key_Tab)
			verify(dialog.second.activeFocus)
			keyClick(Qt.Key_Tab)
			verify(dialog.first.activeFocus)
			keyClick(Qt.Key_Backtab)
			verify(dialog.second.activeFocus)
		}

		// A spin box passes composed events on: the page below the dialog must not get them
		function test_aDoubleClickStaysInTheDialog() {
			areaBelow.doubleClicks = 0
			let dialog = open(passingComp)
			tryVerify(function() { return dialog.mapToItem(root, 0, 0).x > 0 })
			mouseDoubleClickSequence(dialog, 50, 50)
			compare(areaBelow.doubleClicks, 0)
		}

		// "Yes" clicked twice: the second click must not reach the row behind the dialog
		function test_theSecondClickDoesNotReachThePage() {
			waitForNextClick()
			areaBelow.doubleClicks = 0
			areaBelow.clicks = 0
			let dialog = open(answerComp)
			tryVerify(function() { return dialog.mapToItem(root, 0, 0).x > 0 })
			let point = dialog.mapToItem(root, 50, 50)
			mouseDoubleClickSequence(root, point.x, point.y)
			compare(ModalDialogManager.count, 0)
			compare(areaBelow.doubleClicks, 0)
			compare(areaBelow.clicks, 0)
		}

		function test_aClickElsewhereReachesThePageAtOnce() {
			waitForNextClick()
			let dialog = open(answerComp)
			tryVerify(function() { return dialog.mapToItem(root, 0, 0).x > 0 })
			let point = dialog.mapToItem(root, 50, 50)
			areaBelow.clicks = 0
			mouseClick(root, point.x, point.y)
			compare(ModalDialogManager.count, 0)
			mouseClick(root, point.x + 100, point.y + 100)
			compare(areaBelow.clicks, 1)
		}

		// The first click on a button closes its tooltip: the second one is for the button too
		function test_aClosedTooltipKeepsNoClickAway() {
			waitForNextClick()
			open(tooltipComp)
			ModalDialogManager.backgroundItem.visible = false
			areaBelow.clicks = 0
			mouseClick(root, 400, 400)
			compare(areaBelow.clicks, 1)
			ModalDialogManager.closeByComp(tooltipComp)
			compare(ModalDialogManager.count, 0)
			mouseClick(root, 400, 400)
			compare(areaBelow.clicks + areaBelow.doubleClicks, 2)
		}

		// The view of the dialogs lies over all pages
		function test_thePageShowsItsCursors() {
			waitForNextClick()
			mouseMove(root, 700, 500)
			compare(WindowInspector.cursorShape(root), Qt.ArrowCursor)
			mouseMove(opener, opener.width / 2, opener.height / 2)
			tryVerify(function() { return WindowInspector.cursorShape(root) === Qt.IBeamCursor })
		}

		function test_aClosedDialogGivesTheFocusBack() {
			open(dialogComp)
			let inner = open(dialogComp)
			keyClick(Qt.Key_Tab)
			verify(inner.first.activeFocus)

			ModalDialogManager.closeDialog()
			tryCompare(ModalDialogManager, "count", 1)
			verify(!opener.activeFocus)

			ModalDialogManager.closeDialog()
			tryCompare(opener, "activeFocus", true)
		}

		function test_twoDialogsClosedAtOnceGiveTheFocusBack() {
			open(dialogComp)
			keyClick(Qt.Key_Tab)
			open(dialogComp)
			ModalDialogManager.closeDialog()
			ModalDialogManager.closeDialog()
			tryCompare(opener, "activeFocus", true)
		}

		// The answer of the dialog has put the focus on another field, e.g. on the password after a registration
		function test_aFocusSetByTheAnswerStays() {
			open(dialogComp)
			keyClick(Qt.Key_Tab)
			neighbor.forceActiveFocus()
			ModalDialogManager.closeDialog()
			wait(50)
			verify(neighbor.activeFocus)
		}

		// The list of a combo box: the keys stay with the box
		function test_aPopupLeavesTheFocus() {
			open(popupComp)
			verify(opener.activeFocus)
			neighbor.forceActiveFocus()
			ModalDialogManager.closeDialog()
			wait(50)
			verify(neighbor.activeFocus)
		}

		function test_aPageShownBehindADialogWaitsForIt() {
			let dialog = open(dialogComp)
			keyClick(Qt.Key_Tab)
			ModalDialogManager.focusPage(page)
			verify(dialog.first.activeFocus)

			opener.visible = false
			ModalDialogManager.closeDialog()
			tryCompare(page, "activeFocus", true)
			opener.visible = true
		}
	}
}
