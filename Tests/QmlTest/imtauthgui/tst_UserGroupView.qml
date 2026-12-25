import QtQuick 2.12
import QtTest 1.12
import imtcontrols 1.0
import imtauthgui 1.0
import imtauthGroupsSdl 1.0

/**
	A group is not saved without its name: the editor refuses the save, opens the page General
	and marks the field.
*/
TestCase {
	id: testCase

	name: "UserGroupView"
	when: windowShown

	Component {
		id: viewComp

		UserGroupView {
			width: 1000
			height: 700
		}
	}

	Component {
		id: groupDataComp

		GroupData {
		}
	}

	function init(){
		failOnWarning(/ReferenceError|TypeError/)
	}

	function createView(name){
		let model = createTemporaryObject(groupDataComp, testCase, {"m_name": name})
		// TestCase itself is invisible, the editor needs a visible parent
		let view = createTemporaryObject(viewComp, testCase.parent, {"model": model})
		verify(view !== null, "The editor is created")
		let nameInput = null
		tryVerify(function(){
			nameInput = findChild(view, "GroupNameInput")
			return nameInput !== null
		}, 3000, "The page General is shown")
		view.updateGui()
		return {"view": view, "nameInput": nameInput}
	}

	function test_anEmptyNameIsNotSaved(){
		let context = createView("")
		verify(!context.nameInput.errorShown, "No error before the save")

		verify(!context.view.acceptsSave())
		verify(context.nameInput.errorShown, "The save marks the field")
		compare(context.nameInput.errorText, "Enter the name of the group")
	}

	function test_aNameOfSpacesIsNotSaved(){
		let context = createView("   ")
		verify(!context.view.acceptsSave())
	}

	function test_aNamedGroupIsSaved(){
		let context = createView("Operators")
		verify(context.view.acceptsSave())
		verify(!context.nameInput.errorShown)
	}

	// Opened inside a section of the organization, the editor shows its pages as tabs, not as a second menu
	function test_thePagesAreTabs(){
		let context = createView("Operators")
		let pages = findChild(context.view, "GroupEditorPages")
		verify(pages.tabsOnTop)
		let usersTab = findChild(pages, "Tab_Users")
		verify(usersTab !== null && usersTab.visible)
		// The tabs are placed when the row is polished: a click before that hits another tab
		tryVerify(function(){ return usersTab.width > 0 && usersTab.x > 0 }, 3000, "The tabs are laid out")
		waitForRendering(usersTab)
		mouseClick(usersTab)
		compare(pages.currentIndex, pages.getIndexById("Users"))
	}
}
