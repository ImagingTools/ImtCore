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

	Component {
		id: policyComp
		PasswordPolicyController {}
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

		function test_secondFactorIsAskedForWhenNeeded(){
			let dialog = open(false)
			fill(dialog)
			let code = findChild(dialog, "MfaCodeInput")
			verify(!code.visible)

			// No mistake of the user: the field appears without an error, and nothing typed is lost
			dialog.isWaiting = true
			AuthorizationController.changePasswordFailed("", ["SecondFactorRequired"])
			compare(ModalDialogManager.count, 1)
			verify(code.visible)
			verify(!code.errorShown)
			tryVerify(function(){ return code.controlItem.activeFocus })
			compare(findChild(dialog, "NewPasswordInput").text, "a new password")
			verify(!dialog.buttonIsEnabled(Enums.save), "the code is missing")

			code.text = "111111"
			verify(dialog.buttonIsEnabled(Enums.save))
			compare(dialog.contentItem.mfaCode, "111111")

			dialog.isWaiting = true
			AuthorizationController.changePasswordFailed("", ["SecondFactorInvalid"])
			verify(code.errorShown)
			compare(code.text, "")
			compare(findChild(dialog, "NewPasswordInput").text, "a new password")
		}

		function test_temporaryPasswordIsTold_data(){
			return [
				{tag: "another user", assigned: true, policy: {assignedPasswordTemporary: true, temporaryPasswordLifetime: 7}, shown: true, days: true},
				{tag: "unlimited", assigned: true, policy: {assignedPasswordTemporary: true, temporaryPasswordLifetime: 0}, shown: true, days: false},
				{tag: "own password", assigned: false, policy: {assignedPasswordTemporary: true, temporaryPasswordLifetime: 7}, shown: false},
				{tag: "switched off", assigned: true, policy: {assignedPasswordTemporary: false, temporaryPasswordLifetime: 7}, shown: false},
				{tag: "older server", assigned: true, policy: {}, shown: false}
			]
		}

		function test_temporaryPasswordIsTold(data){
			let policy = policyComp.createObject(root)
			policy.applyPolicy(Object.assign({minLength: 8, maxLength: 0, requireLowercase: false, requireUppercase: false,
					requireDigit: false, requireSpecialChar: false, rejectLoginAsPassword: false, blocklistUsed: false, historyDepth: 0}, data.policy))
			ModalDialogManager.openDialog(dialogComp, {"currentPasswordInputVisible": false, "isAssigned": data.assigned, "policy": policy})
			let dialog = ModalDialogManager.topItem
			tryVerify(function(){ return findChild(dialog, "PasswordHint") !== null })
			let hint = findChild(dialog, "PasswordHint")
			compare(hint.visible, data.shown)
			if (data.shown){
				compare(hint.text.indexOf("7") >= 0, data.days)
			}
			ModalDialogManager.closeDialog()
			policy.destroy()
		}

		function test_refusalKeepsTheDialogOpen_data(){
			return [
				{tag: "reused password", currentVisible: false, rules: ["PasswordReused"], field: "NewPasswordInput"},
				{tag: "wrong current password", currentVisible: true, rules: ["InvalidCredentials"], field: "CurrentPasswordInput"},
				{tag: "locked account", currentVisible: true, rules: ["AccountLocked"], field: "CurrentPasswordInput"},
				{tag: "expired temporary password", currentVisible: false, rules: ["TemporaryPasswordExpired"], field: "NewPasswordInput"},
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
