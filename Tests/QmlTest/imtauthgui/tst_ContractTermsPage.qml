import QtQuick 2.12
import QtTest 1.12
import imtauthgui 1.0
import Acf 1.0
import imtcontrols 1.0

/**
	The terms page of a contract: the text agreed runs over several lines and goes back to the working copy as written.
*/
TestCase {
	id: testCase

	name: "ContractTermsPage"

	Component {
		id: editorComp

		QtObject {
			property var draft: ({})
			property bool isEditable: true
			property int changeCount: 0

			function availableTypes(){
				return []
			}

			function applyType(typeId){
			}

			function markChanged(){
				changeCount++
			}
		}
	}

	Component {
		id: pageComp

		Item {
			width: 900
			height: 700

			property alias page: termsPage

			ContractTermsPage {
				id: termsPage
			}
		}
	}

	function init(){
		failOnWarning(/ReferenceError|TypeError/)
	}

	function createPage(editor){
		let holder = createTemporaryObject(pageComp, testCase)
		verify(holder !== null, "The page is created")
		holder.page.editor = editor
		holder.page.updateGui()
		return holder.page
	}

	function test_theTermsRunOverSeveralLines(){
		let editor = createTemporaryObject(editorComp, testCase, {"draft": {"name": "Supply", "terms": "First line\nSecond line"}})
		let page = createPage(editor)
		let field = findChild(page, "ContractTermsText")
		verify(field !== null, "The terms are written in a multi-line field")
		compare(field.text, "First line\nSecond line")
		compare(editor.changeCount, 0, "Showing the copy changes nothing")
		verify(field.height >= 3 * Style.controlHeightS, "The field shows several lines: " + field.height)
		verify(field.width > Style.sizeHintM, "The field takes the row: " + field.width)

		field.text = "Pay in 30 days\nDeliver in 5"
		verify(editor.changeCount > 0, "An edit marks the copy changed")
		page.updateModel()
		compare(editor.draft.terms, "Pay in 30 days\nDeliver in 5")
	}

	function test_aContractThatIsNotEditableShowsItsTermsOnly(){
		let editor = createTemporaryObject(editorComp, testCase, {"draft": {"name": "Supply", "terms": "Fixed"}, "isEditable": false})
		let page = createPage(editor)
		let field = findChild(page, "ContractTermsText")
		compare(field.text, "Fixed")
		verify(field.readOnly)
	}
}
