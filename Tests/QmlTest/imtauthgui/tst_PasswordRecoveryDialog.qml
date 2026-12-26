import QtQuick 2.12
import QtTest 1.12
import com.imtcore.imtqml 1.0
import imtcontrols 1.0
import imtauthgui 1.0

/// The pages of the password recovery: each one is as tall as its form and gets the keyboard focus
Item {
	id: root
	width: 900
	height: 700

	DialogManagerView {
		id: dialogView
		anchors.fill: parent
	}

	Component {
		id: dialogComp
		PasswordRecoveryDialog {}
	}

	TestCase {
		name: "PasswordRecoveryDialog"
		when: windowShown

		function initTestCase(){
			ModalDialogManager.activeView = dialogView
		}

		function cleanup(){
			while (ModalDialogManager.count > 0){
				ModalDialogManager.closeDialog()
			}
		}

		function open(){
			ModalDialogManager.openDialog(dialogComp, {})
			let dialog = ModalDialogManager.topItem
			tryVerify(function(){ return findChild(dialog, "EmailInput") !== null })
			return dialog
		}

		function test_pages(){
			let dialog = open()
			let email = findChild(dialog, "EmailInput")
			tryVerify(function(){ return email.controlItem.activeFocus })
			tryVerify(function(){ return dialog.contentItem.height > email.height })
			verify(!email.errorShown, "an untouched field is not red")
			verify(!dialog.buttonIsEnabled(Enums.yes))
			email.text = "user@example.test"
			verify(dialog.buttonIsEnabled(Enums.yes))

			dialog.openPage(2)
			tryVerify(function(){ return findChild(dialog, "RecoveryCodeInput") !== null })
			let code = findChild(dialog, "RecoveryCodeInput")
			tryVerify(function(){ return code.controlItem.activeFocus })
			tryVerify(function(){ return dialog.contentItem.height > code.height })
			verify(!dialog.buttonIsEnabled(Enums.yes))
			keyClick(Qt.Key_1)
			verify(dialog.buttonIsEnabled(Enums.yes))
		}

		// A wrong code used to bring back the same page without a word
		function test_aWrongCodeIsTold(){
			let dialog = open()
			dialog.openPage(2)
			tryVerify(function(){ return findChild(dialog, "RecoveryCodeInput") !== null })
			let code = findChild(dialog, "RecoveryCodeInput")
			tryVerify(function(){ return code.controlItem.activeFocus })
			keyClick(Qt.Key_1)
			dialog.refuseCode()
			verify(code.errorShown)
			keyClick(Qt.Key_2)
			verify(!code.errorShown)
			dialog.refuseCode()
			verify(code.errorShown, "the second refusal is told as well")
		}
	}
}
