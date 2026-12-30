import QtQuick 2.12
import QtTest 1.12
import com.imtcore.imtqml 1.0
import imtcontrols 1.0

Item {
	id: root
	width: 600
	height: 500

	Component {
		id: formComp

		Item {
			id: form
			anchors.fill: parent

			property alias before: before
			property alias time: time
			property alias behind: behind

			CustomTextField { id: before; width: 100 }
			TimeInput { id: time; y: 100; canShowCurrentTime: false; hasTitle: false }
			CustomTextField { id: behind; y: 200; width: 100 }
		}
	}

	DialogManagerView {
		id: dialogView
		anchors.fill: parent
	}

	SignalSpy {
		id: timeSpy
		signalName: "timeChanged"
	}

	TestCase {
		id: testCase

		name: "TimeInput"
		when: windowShown

		function initTestCase(){
			ModalDialogManager.activeView = dialogView
		}

		function createForm(time){
			let form = createTemporaryObject(formComp, root)
			form.time.setTime(time)
			timeSpy.target = form.time
			timeSpy.clear()
			waitForRendering(form)
			return form
		}

		// Tab used to stay in the field, its popup took the focus and gave it back again and again
		function test_tabGoesThroughTheField(){
			let form = createForm("04:30")
			form.before.forceActiveFocus()
			keyClick(Qt.Key_Tab)
			verify(form.time.inputItem.activeFocus)
			compare(ModalDialogManager.count, 1)
			keyClick(Qt.Key_Tab)
			tryVerify(function(){ return form.behind.activeFocus })
			compare(ModalDialogManager.count, 0)
			keyClick(Qt.Key_Backtab)
			verify(form.time.inputItem.activeFocus)
			keyClick(Qt.Key_Backtab)
			tryVerify(function(){ return form.before.activeFocus })
			compare(form.time.selectedTime, "04:30")
			compare(timeSpy.count, 0, "a visit without an edit changes nothing")
		}

		function test_typedTimeIsTaken(){
			let form = createForm("04:30")
			form.time.inputItem.forceActiveFocus()
			form.time.inputItem.text = "05:15"
			keyClick(Qt.Key_Tab)
			compare(form.time.selectedTime, "05:15")
			compare(timeSpy.count, 1)
		}
	}
}
