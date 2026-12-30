import QtQuick 2.12
import QtTest 1.12
import com.imtcore.imtqml 1.0
import imtcontrols 1.0
import imtauthgui 1.0

/// A refused password change used to close the dialog: the reason was told in a corner and everything had to be typed again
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
		ChangePasswordDialog {
			login: "user"
		}
	}

	SignalSpy {
		id: changedSpy
		signalName: "passwordChanged"
	}

	TestCase {
		name: "ChangePasswordDialog"
		when: windowShown

		function initTestCase(){
			ModalDialogManager.activeView = dialogView
		}

		function cleanup(){
			while (ModalDialogManager.count > 0){
				ModalDialogManager.closeDialog()
			}
		}

		function open(currentPasswordInputVisible){
			ModalDialogManager.openDialog(dialogComp, {"currentPasswordInputVisible": currentPasswordInputVisible})
			let dialog = ModalDialogManager.topItem
			tryVerify(function(){ return findChild(dialog, "NewPasswordInput") !== null })
			changedSpy.clear()
			changedSpy.target = dialog
			return dialog
		}

		function fill(dialog){
			findChild(dialog, "CurrentPasswordInput").text = "the current one"
			findChild(dialog, "NewPasswordInput").text = "a new password"
			findChild(dialog, "ConfirmPasswordInput").text = "a new password"
			verify(dialog.buttonIsEnabled(Enums.save))
		}

		function test_refusalKeepsTheDialogOpen_data(){
			return [
				{tag: "reused password", currentVisible: false, rules: ["PasswordReused"], field: "NewPasswordInput"},
				{tag: "wrong current password", currentVisible: true, rules: ["InvalidCredentials"], field: "CurrentPasswordInput"},
				{tag: "reset not allowed", currentVisible: false, rules: ["InvalidCredentials"], field: "NewPasswordInput"},
				{tag: "no answer", currentVisible: false, rules: [], field: "NewPasswordInput"}
			]
		}

		function test_refusalKeepsTheDialogOpen(data){
			let dialog = open(data.currentVisible)
			fill(dialog)

			// The answer of the server, without the request
			dialog.isWaiting = true
			AuthorizationController.changePasswordFailed("", data.rules)

			compare(ModalDialogManager.count, 1)
			verify(!dialog.isWaiting)
			let field = findChild(dialog, data.field)
			verify(field.errorShown)
			tryVerify(function(){ return field.controlItem.activeFocus })
			compare(findChild(dialog, "NewPasswordInput").text, "a new password")

			keyClick(Qt.Key_1)
			verify(!field.errorShown, "the refusal belongs to the previous input")
		}

		function test_successClosesTheDialog(){
			let dialog = open(false)
			fill(dialog)
			dialog.isWaiting = true
			AuthorizationController.changePasswordSuccessfully()
			compare(changedSpy.count, 1)
			compare(changedSpy.signalArguments[0][0], "a new password")
			tryCompare(ModalDialogManager, "count", 0)
		}

		// A change started elsewhere, e.g. in the profile, is no answer for this dialog
		function test_foreignAnswerIsIgnored(){
			let dialog = open(false)
			fill(dialog)
			AuthorizationController.changePasswordFailed("", ["PasswordReused"])
			verify(!findChild(dialog, "NewPasswordInput").errorShown)
			compare(ModalDialogManager.count, 1)
		}
	}
}
