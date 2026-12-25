import QtQuick 2.12
import QtTest 1.12
import imtauthgui 1.0
import imtauthRolesSdl 1.0

/**
	The Role-ID of a new role is made from its name; a stored role keeps its ID when it is renamed,
	because other roles, users and groups refer to it.
*/
TestCase {
	id: testCase

	name: "RoleView"
	when: windowShown

	Component {
		id: viewComp

		RoleView {
			width: 1000
			height: 700
		}
	}

	function init(){
		failOnWarning(/ReferenceError|TypeError/)
	}

	function createView(roleId, name){
		let model = createTemporaryObject(roleDataComp, testCase, {"m_roleId": roleId, "m_name": name})
		// TestCase itself is invisible, the editor needs a visible parent
		let view = createTemporaryObject(viewComp, testCase.parent, {"model": model})
		verify(view !== null, "The editor is created")
		let nameInput = null
		tryVerify(function(){
			nameInput = findChild(view, "RoleNameInput")
			return nameInput !== null
		}, 3000, "The page General is shown")
		view.updateGui()
		return {"view": view, "nameInput": nameInput, "idInput": findChild(view, "RoleIdInput")}
	}

	Component {
		id: roleDataComp

		RoleData {
		}
	}

	function rename(context, name){
		context.nameInput.text = name
		context.nameInput.editingFinished()
	}

	function test_aNewRoleTakesItsIdFromTheName(){
		let context = createView("", "")
		verify(!context.view.isRoleIdFixed)

		rename(context, "Sales Manager")
		compare(context.idInput.text, "SalesManager")
		rename(context, "Sales Lead")
		compare(context.idInput.text, "SalesLead", "Until the save the ID follows the name")
		// The model shown again keeps the role new: the ID was made here
		context.view.updateGui()
		verify(!context.view.isRoleIdFixed)
	}

	function test_aStoredRoleKeepsItsId(){
		let context = createView("purchaser", "Purchaser")
		verify(context.view.isRoleIdFixed, "The ID came with the stored role")
		compare(context.idInput.text, "purchaser")

		rename(context, "Senior Purchaser")
		compare(context.idInput.text, "purchaser", "Renaming keeps the ID")
		compare(context.idInput.description, "It stays the same when the role is renamed")
	}

	function test_theIdIsFixedOnceTheRoleIsSaved(){
		let context = createView("", "")
		rename(context, "Auditor")
		compare(context.idInput.text, "Auditor")

		context.view.documentSaved()
		verify(context.view.isRoleIdFixed)
		rename(context, "Chief Auditor")
		compare(context.idInput.text, "Auditor")
	}
}
