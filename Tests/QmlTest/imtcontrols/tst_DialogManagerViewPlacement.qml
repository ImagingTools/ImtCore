import QtQuick 2.12
import QtTest 1.12
import Acf 1.0
import imtcontrols 1.0

/**
	Where the dialog manager puts a popup opened at a point: inside the window.
*/
TestCase {
	id: testCase

	name: "DialogManagerViewPlacement"
	when: windowShown

	Component {
		id: viewComp

		DialogManagerView {
			width: 800
			height: 600
		}
	}

	Component {
		id: popupComp

		// What the manager sets on a popup, as PopupView has it
		Item {
			property Item root: null
			property string uuid: ""
			property bool centered: false
			width: 300
			height: 200
		}
	}

	function cleanup(){
		while (ModalDialogManager.count > 0)
			ModalDialogManager.closeDialog()
	}

	function openAt(x){
		createTemporaryObject(viewComp, testCase.parent)
		ModalDialogManager.openDialog(popupComp, {"x": x, "y": 40})
		tryCompare(ModalDialogManager, "count", 1)
		return ModalDialogManager.topItem
	}

	// A button near the right edge: the popup moves left so all of it is seen
	function test_aPopupPastTheRightEdgeMovesInside(){
		let popup = openAt(700)
		compare(popup.mapToItem(null, popup.width, 0).x, 800)
		compare(popup.y, 40)
	}

	function test_aPopupInsideStaysWhereItWasOpened(){
		let popup = openAt(100)
		compare(popup.x, 100)
	}

	function test_aPopupGrowingPastTheEdgeMovesInside(){
		let popup = openAt(400)
		compare(popup.x, 400)
		popup.width = 500
		compare(popup.mapToItem(null, popup.width, 0).x, 800)
	}
}
