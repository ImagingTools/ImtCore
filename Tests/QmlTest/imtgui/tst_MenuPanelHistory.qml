import QtQuick 2.12
import QtTest 1.12
import com.imtcore.imtqml 1.0
import imtcontrols 1.0
import imtgui 1.0
import imtauthgui 1.0

TestCase {
	id: testCase

	name: "MenuPanelHistory"
	when: windowShown

	Component {
		id: menuComp

		MenuPanel {
			height: 400
		}
	}

	Component {
		id: modelComp

		TreeItemModel {
		}
	}

	function pagesModel(ids){
		let model = createTemporaryObject(modelComp, testCase)
		for (let i = 0; i < ids.length; ++i){
			let index = model.insertNewItem()
			model.setData("id", ids[i], index)
			model.setData("name", ids[i], index)
			model.setData("icon", "", index)
		}

		return model
	}

	function cleanup(){
		NavigationController.clear()
	}

	// "Back" does not lead to the pages and documents of the previous organization
	function test_theHistoryStartsAnewWithTheOrganization_data(){
		return [
			{"tag": "the shown page stays", "pages": ["Vendors", "Devices"], "shown": "Devices"},
			{"tag": "the shown page is gone", "pages": ["Search"], "shown": "Search"}
		]
	}

	function test_theHistoryStartsAnewWithTheOrganization(data){
		NavigationController.clear()
		let menu = createTemporaryObject(menuComp, testCase.parent)
		menu.model = pagesModel(["Vendors", "Devices"])
		menu.setActivePage("Vendors")
		menu.setActivePage("Devices")
		verify(NavigationController.hasPrev())

		let previousTenantId = AuthorizationController.currentTenantId
		AuthorizationController.currentTenantId = "next-organization"
		menu.model = pagesModel(data.pages)
		let history = [NavigationController.hasPrev(), NavigationController.currentPath, NavigationController.hasNext()]
		AuthorizationController.currentTenantId = previousTenantId

		compare(history, [false, data.shown, false])
	}

	// A request for help names the page as the menu does, not by its technical ID
	function test_theShownPageIsNamedAsInTheMenu(){
		NavigationController.clear()
		let model = pagesModel(["TestAccounts", "TestDevices"])
		model.setData("name", "Customers", 0)
		model.setData("name", "Hardware Products", 1)

		let menu = createTemporaryObject(menuComp, testCase.parent)
		menu.model = model
		menu.setActivePage("TestAccounts")
		let first = EntityContext.current().pageName
		menu.setActivePage("TestDevices")
		let second = EntityContext.current().pageName

		compare([first, second], ["Customers", "Hardware Products"])
	}
}
