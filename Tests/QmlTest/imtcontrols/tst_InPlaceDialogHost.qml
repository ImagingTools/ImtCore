import QtQuick 2.12
import QtTest 1.12
import Acf 1.0
import imtcontrols 1.0

/**
	A dialog shown in place of a page: it fills the place, keeps its own buttons and logic, and closes as in a window.
*/
TestCase {
	id: testCase

	name: "InPlaceDialogHost"
	when: windowShown

	Component {
		id: hostComp

		InPlaceDialogHost {
			width: 700
			height: 500
		}
	}

	// A dialog with Save that keeps it open and Close, and a question of its own before it is left
	Component {
		id: dialogComp

		Dialog {
			id: testDialog

			property string itemId: ""
			property bool keepChanges: false
			property var saved: []

			width: 300
			notClosingButtons: Enums.save

			onStarted: {
				addButton(Enums.save, "Save", true, false, "primary")
				addButton(Enums.close, "Close", true)
			}

			onFinished: {
				if (buttonId == Enums.save)
					testDialog.saved.push(testDialog.itemId)
			}

			function requestClose(callback) {
				callback(!testDialog.keepChanges)
			}

			contentComp: Component {
				Rectangle {
					objectName: "TestDialogContent"
					width: 200
					height: 100
				}
			}
		}
	}

	Component {
		id: spyComp

		SignalSpy {
			signalName: "closed"
		}
	}

	function init(){
		failOnWarning(/ReferenceError|TypeError/)
	}

	function openDialog(){
		let host = createTemporaryObject(hostComp, testCase.parent)
		let dialog = host.open(dialogComp, {"itemId": "t1"})
		verify(dialog !== null)
		return {"host": host, "dialog": dialog, "spy": createTemporaryObject(spyComp, testCase, {"target": host})}
	}

	function test_theDialogFillsThePlace(){
		let context = openDialog()
		compare(context.dialog.itemId, "t1", "The parameters are given")
		compare(context.dialog.width, 700)
		compare(context.dialog.height, 500)
		tryVerify(function(){ return context.dialog.contentItem !== null })
		compare(context.dialog.contentItem.width, 700)
		verify(context.dialog.contentItem.height > 400, "The content takes the height under the buttons")
		compare(context.dialog.buttonsModel.count, 2, "The dialog was started")
	}

	function test_aButtonClosesAsInAWindow(){
		let context = openDialog()
		context.dialog.finished(Enums.save)
		verify(context.host.isOpen, "Save keeps the dialog")
		compare(context.dialog.saved, ["t1"])

		context.dialog.finished(Enums.close)
		verify(!context.host.isOpen)
		compare(context.spy.count, 1)
	}

	function test_theDialogIsAskedBeforeItIsLeft(){
		let context = openDialog()
		context.dialog.keepChanges = true
		let answers = []
		context.host.requestClose(function(closed){ answers.push(closed) })
		compare(answers, [false])
		verify(context.host.isOpen, "The user keeps the dialog")

		context.dialog.keepChanges = false
		context.host.requestClose(function(closed){ answers.push(closed) })
		compare(answers, [false, true])
		verify(!context.host.isOpen)
		compare(context.spy.count, 1)
	}
}
