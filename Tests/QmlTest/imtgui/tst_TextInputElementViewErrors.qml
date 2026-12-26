import QtQuick 2.15
import QtTest 1.12
import imtgui 1.0

/**
	The error of a checked field: told after an edit or a save, in a row the field keeps, so the form does not move.
*/
TestCase {
	id: testCase

	name: "TextInputElementViewErrors"
	when: windowShown

	RegularExpressionValidator {
		id: notEmpty
		regularExpression: /^(?!\s*$).+/
	}

	Component {
		id: fieldComp

		TextInputElementView {
			width: 600
			name: "Name"
			showErrorWhenInvalid: true
			errorText: "Enter the name"
			textInputValidator: notEmpty
			deferErrorUntilEdited: true
		}
	}

	Component {
		id: immediateFieldComp

		TextInputElementView {
			width: 600
			name: "Code"
			showErrorWhenInvalid: true
			textInputValidator: notEmpty
		}
	}

	Component {
		id: plainFieldComp

		TextInputElementView {
			width: 600
			name: "Note"
		}
	}

	function errorOf(field){
		return findChild(field, "FieldErrorText")
	}

	function test_anUntouchedFieldTellsNothing(){
		// TestCase itself is invisible, the field needs a visible parent
		let field = createTemporaryObject(fieldComp, testCase.parent)
		waitForRendering(field)
		verify(!field.acceptableInput, "The empty field is not valid")
		verify(!field.errorShown, "Not before an edit or a save")
		compare(errorOf(field), null, "No empty row under a field without an error")
		let height = field.height

		// A save shows what is missing
		field.revealError()
		verify(field.errorShown)
		verify(errorOf(field) !== null)
		tryVerify(function(){ return field.height > height })

		// A corrected field gives the row of the error back
		field.text = "Anna"
		tryVerify(function(){ return field.acceptableInput })
		verify(!field.errorShown)
		tryVerify(function(){ return errorOf(field) === null })
		tryCompare(field, "height", height)
	}

	function test_anEditRevealsTheError(){
		let field = createTemporaryObject(fieldComp, testCase.parent)
		field.textEdited()
		verify(field.errorShown, "Edited and left empty, the field is told")
	}

	function test_aFieldTellsAtOnceUnlessItDefers(){
		// Forms that did not opt in keep telling the error at once
		let field = createTemporaryObject(immediateFieldComp, testCase.parent)
		waitForRendering(field)
		verify(!field.deferErrorUntilEdited)
		verify(field.errorShown)
		verify(errorOf(field) !== null)
	}

	function test_aFieldWithoutACheckHasNoErrorRow(){
		let field = createTemporaryObject(plainFieldComp, testCase.parent)
		compare(errorOf(field), null)
	}
}
