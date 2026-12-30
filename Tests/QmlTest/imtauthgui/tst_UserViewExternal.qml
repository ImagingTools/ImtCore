import QtQuick 2.12
import QtTest 1.12
import imtauthgui 1.0
import imtauthUsersSdl 1.0

/**
	The editor of an external user: the organization created it outside of it, so it has no roles and groups there
	and the editor says where its permissions come from.
*/
TestCase {
	id: testCase

	name: "UserViewExternal"
	when: windowShown

	Component {
		id: viewComp

		UserView {
			width: 1000
			height: 700
			model: UserData {}
		}
	}

	function init(){
		failOnWarning(/ReferenceError|TypeError/)
	}

	function pageIds(view){
		let pages = findChild(view, "UserEditorPages")
		let ids = []
		for (let i = 0; i < pages.pagesModel.count; i++)
			ids.push(pages.pagesModel.get(i).id)
		return ids
	}

	function test_anExternalUserHasNoRolesAndGroups(){
		// TestCase itself is invisible, the editor needs a visible parent
		let view = createTemporaryObject(viewComp, testCase.parent)
		verify(view !== null, "The editor is created")
		verify(pageIds(view).indexOf("Roles") >= 0, "A member has its roles")
		verify(pageIds(view).indexOf("Groups") >= 0, "A member has its groups")
		let hint = findChild(view, "ExternalUserHint")
		verify(hint !== null)
		verify(!hint.visible, "A member gets no hint")

		view.isExternal = true
		let ids = pageIds(view)
		compare(ids.indexOf("Roles"), -1)
		compare(ids.indexOf("Groups"), -1)
		verify(ids.indexOf("General") >= 0)
		hint = findChild(view, "ExternalUserHint")
		tryVerify(function(){ return hint.visible }, 2000, "The hint says where the permissions come from")
		verify(hint.text.indexOf("contracts with people") > 0, hint.text)
	}
}
