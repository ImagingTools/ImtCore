import QtQuick 2.12
import QtTest 1.12
import imtgui 1.0
import imtcontrols 1.0

/**
	While the data of a view are loaded, its form is covered: it takes neither the mouse nor the keys.
*/
TestCase {
	id: testCase

	name: "ViewBaseSkeleton"
	when: windowShown

	Component {
		id: viewComp

		ViewBase {
			width: 800
			height: 600

			property alias nameField: nameInput
			property alias numberField: numberInput

			Column {
				width: 600

				TextInput {
					id: nameInput
					width: 600
					height: 30
					activeFocusOnTab: true
				}

				TextInput {
					id: numberInput
					width: 600
					height: 30
					activeFocusOnTab: true
				}
			}
		}
	}

	function createView(){
		let view = createTemporaryObject(viewComp, testCase.parent)
		verify(view)

		return view
	}

	// Goes through more fields than the form has, and types into whatever has the focus
	function typeEverywhere(){
		for (let i = 0; i < 4; ++i){
			keyClick(Qt.Key_Tab)
			keyClick("x")
		}
	}

	function test_openFormTakesTheKeys(){
		let view = createView()
		typeEverywhere()
		verify(view.nameField.text !== "")
		verify(view.numberField.text !== "")
	}

	function test_skeletonKeepsTheKeysOut(){
		let view = createView()
		view.showSkeleton()
		typeEverywhere()
		compare(view.nameField.text, "")
		compare(view.numberField.text, "")

		view.showContent()
		typeEverywhere()
		verify(view.nameField.text !== "")
	}

	function test_skeletonKeepsTheMouseOut(){
		let view = createView()
		view.showSkeleton()
		tryVerify(function(){ return view.skeletonVisible })
		mouseClick(view, 100, view.viewContentY + 15)
		keyClick("x")
		compare(view.nameField.text, "")
	}

	// A form that is read again, for example after a change of its document by the server
	function test_focusedFieldTakesNoKeysUnderTheSkeleton(){
		let view = createView()
		view.nameField.forceActiveFocus()
		keyClick("a")
		compare(view.nameField.text, "a")
		view.showSkeleton()
		keyClick("b")
		compare(view.nameField.text, "a")
		view.showContent()
		view.nameField.forceActiveFocus()
		keyClick("c")
		compare(view.nameField.text, "ac")
	}

	function test_formThatCouldNotBeReadTakesNoKeys(){
		let view = createView()
		view.showLoadError("The document could not be read")
		typeEverywhere()
		compare(view.nameField.text, "")
		compare(view.numberField.text, "")
	}
}
