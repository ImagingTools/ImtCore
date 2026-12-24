import QtQuick 2.12
import QtTest 1.12
import com.imtcore.imtqml 1.0
import imtcontrols 1.0
import imtauthgui 1.0

/// The setup of a required second factor. It used to ask the server before the dialog had got the login and the service:
/// the key stayed empty and nobody could sign in
Item {
	id: root
	width: 900
	height: 700

	DialogManagerView {
		id: dialogView
		anchors.fill: parent
	}

	MfaApiClient {
		id: client

		property var calls: []

		function beginEnrollment(login, password){
			client.calls.push(["begin", login, password])
		}

		function completeEnrollment(login, password, code){
			client.calls.push(["complete", login, password, code])
		}
	}

	Component {
		id: dialogComp
		MfaEnrollmentDialog {}
	}

	TestCase {
		name: "MfaEnrollmentDialog"
		when: windowShown

		function initTestCase(){
			ModalDialogManager.activeView = dialogView
		}

		function init(){
			client.calls = []
		}

		function cleanup(){
			while (ModalDialogManager.count > 0){
				ModalDialogManager.closeDialog()
			}
		}

		function open(apiClient){
			ModalDialogManager.openDialog(dialogComp, {"login": "user", "password": "secret", "apiClient": apiClient})
			let dialog = ModalDialogManager.topItem
			tryVerify(function(){ return findChild(dialog, "MfaEnrollmentCodeInput") !== null })
			return dialog
		}

		function test_setup(){
			let dialog = open(client)
			tryCompare(client.calls, "length", 1)
			compare(client.calls[0], ["begin", "user", "secret"])
			let code = findChild(dialog, "MfaEnrollmentCodeInput")
			verify(code.readOnly, "there is no key yet")

			client.enrollmentStarted("KEY234", "otpauth://totp/test")
			compare(findChild(dialog, "MfaSecretInput").text, "KEY234")
			compare(findChild(dialog, "MfaUriInput").text, "otpauth://totp/test")
			tryVerify(function(){ return code.controlItem.activeFocus })
			verify(!dialog.buttonIsEnabled(Enums.apply))

			code.text = "123456"
			verify(dialog.buttonIsEnabled(Enums.apply))
			dialog.finished(Enums.apply)
			compare(client.calls[1], ["complete", "user", "secret", "123456"])
			verify(!dialog.buttonIsEnabled(Enums.apply), "the answer is awaited")

			client.operationFailed("The code is wrong")
			verify(code.errorShown)
			verify(dialog.buttonIsEnabled(Enums.apply))
			keyClick(Qt.Key_End)
			keyClick(Qt.Key_Backspace)
			verify(!code.errorShown)
			keyClick(Qt.Key_7)
			dialog.finished(Enums.apply)
			compare(client.calls[2][3], "123457")

			client.enrollmentCompleted(["AAAA-1111", "BBBB-2222"])
			verify(dialog.isCompleted)
			compare(dialog.password, "")
			compare(findChild(dialog, "MfaRecoveryCodes").text, "AAAA-1111\nBBBB-2222")
			tryVerify(function(){ return findChild(dialog, "CopyRecoveryCodesButton").activeFocus })
		}

		function test_setupThatCannotStart_data(){
			return [
				{tag: "refused by the server", apiClient: client, message: "The account is disabled"},
				{tag: "no service", apiClient: null, message: ""}
			]
		}

		function test_setupThatCannotStart(data){
			let dialog = open(data.apiClient)
			if (data.apiClient){
				client.operationFailed(data.message)
			}

			let error = findChild(dialog, "MfaStartError")
			tryVerify(function(){ return error.visible && error.text !== "" })
			verify(!findChild(dialog, "MfaEnrollmentCodeInput").visible)
			verify(!dialog.buttonIsEnabled(Enums.apply))
		}
	}
}
