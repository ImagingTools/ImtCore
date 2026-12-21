import QtQuick 2.12
import QtTest 1.12
import Acf 1.0
import imtcontrols 1.0
import imtgui 1.0

TestCase {
	id: testCase

	name: "TextEditCustom"
	when: windowShown
	width: 600
	height: 400

	Component {
		id: decoratorsComp

		Decorators {}
	}

	Component {
		id: editComp

		TextEditCustom {
			width: 400
			height: 200
			isDinamicHeight: false
			placeHolderText: "anna@example.com\nboris"
		}
	}

	function createEdit(){
		let decorators = createTemporaryObject(decoratorsComp, testCase)
		let edit = createTemporaryObject(editComp, testCase.parent, {"decorator": decorators.textEditDecorator})
		verify(edit.decorator_ !== null, "The box is drawn")
		return edit
	}

	// The edit is as high as its text: a click below the text in the box still starts the typing
	function test_aClickInTheEmptyBoxFocusesTheEdit(){
		let edit = createEdit()
		edit.text = "first"
		mouseClick(edit, 200, 160)
		tryVerify(function(){ return edit.activeFocus }, 1000, "The box takes the focus")
		keyClick(Qt.Key_X)
		compare(edit.text, "firstx", "The typing goes after the text")
	}

	// The hint of a box of several lines is where its text starts, at the top
	function test_theHintOfABoxOfSeveralLinesIsAtTheTop(){
		let edit = createEdit()
		let hint = findChild(edit.decorator_, "placeHolder")
		verify(hint === null || hint.y <= edit.margin, "The hint starts at the top")
		verify(edit.decorator_ !== null)
		for (let i = 0; i < edit.decorator_.children.length; i++){
			let child = edit.decorator_.children[i]
			if (child.text === "anna@example.com\nboris")
				verify(child.y <= edit.margin + 1, "The hint starts at the top, not in the middle: " + child.y)
		}
	}
}
