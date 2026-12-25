import QtQuick 2.12
import QtTest 1.12
import imtauthgui 1.0
import imtauthUsersSdl 1.0

/**
	The e-mail field says what is wrong: an empty field asks for the address, a malformed one shows its form.
*/
TestCase {
	id: testCase

	name: "UserGeneralEditorMail"
	when: windowShown

	Component {
		id: editorComp

		UserGeneralEditor {
			width: 800
			userData: UserData {}
		}
	}

	function init(){
		failOnWarning(/ReferenceError|TypeError/)
	}

	function createEditor(){
		// TestCase itself is invisible, the editor needs a visible parent
		let editor = createTemporaryObject(editorComp, testCase.parent)
		waitForRendering(editor)
		return editor
	}

	function test_anEmptyFieldAsksForTheAddress(){
		let editor = createEditor()
		editor.mailInput.text = ""
		compare(editor.mailInput.errorText, "Enter the email")
	}

	function test_aMalformedAddressShowsItsForm(){
		let editor = createEditor()
		editor.mailInput.text = "anna.example.com"
		verify(!editor.mailInput.acceptableInput)
		compare(editor.mailInput.errorText, "Enter the email in the form name@example.com")
	}

	function test_aCorrectAddressIsAccepted(){
		let editor = createEditor()
		editor.mailInput.text = "anna@example.com"
		verify(editor.mailInput.acceptableInput)
	}
}
