import QtQuick 2.12
import QtTest 1.12
import imtcontrols 1.0

/**
	A required name is accepted once it has a character that is not a space.
*/
TestCase {
	id: testCase

	name: "NotBlankValidator"
	when: windowShown

	Component {
		id: inputComp

		TextInput {
			validator: NotBlankValidator {}
		}
	}

	function test_aNameNeedsMoreThanSpaces_data(){
		return [
			{"tag": "empty", "text": "", "acceptable": false},
			{"tag": "spaces", "text": "   ", "acceptable": false},
			{"tag": "tab and space", "text": "\t ", "acceptable": false},
			{"tag": "name", "text": "Sales", "acceptable": true},
			{"tag": "name with spaces", "text": "  Sales team ", "acceptable": true}
		]
	}

	function test_aNameNeedsMoreThanSpaces(data){
		let input = createTemporaryObject(inputComp, testCase)
		input.text = data.text
		compare(input.acceptableInput, data.acceptable)
	}
}
