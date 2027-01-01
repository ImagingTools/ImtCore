import QtQuick 2.12
import QtTest 1.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0
import imtgui 1.0
import imtauthgui 1.0

TestCase {
	id: testCase

	name: "MenuPanelTabBar"
	when: windowShown

	// The navigation as ThumbnailDecorator lays it out
	Component {
		id: windowComp

		Item {
			id: window

			property alias menu: menuPanel
			property alias bar: tabBar

			width: 390
			height: 600

			MenuPanel {
				id: menuPanel
				anchors.top: parent.top
				anchors.bottom: parent.bottom
			}

			MenuPanelTabBar {
				id: tabBar
				anchors.left: parent.left
				anchors.right: parent.right
				anchors.bottom: parent.bottom
				menuPanel: menuPanel
			}
		}
	}

	Component {
		id: modelComp

		TreeItemModel {
		}
	}

	// The dialogs are shown by a manager view, as in the application
	Component {
		id: dialogViewComp

		DialogManagerView {
			width: 800
			height: 700
		}
	}

	Component {
		id: popupDecoratorComp

		PopupDecorator {}
	}

	property var previousPopupDecorator: null
	property int menuWidth: -1
	property int tabsHeight: -1
	property int previousTabsWidth: 0
	property bool previousTopPanel: false

	function onMenuWidth(value){
		testCase.menuWidth = value
	}

	function onTabsHeight(value){
		testCase.tabsHeight = value
	}

	function init(){
		previousTabsWidth = Style.menuPanelTabsWidth
		previousTopPanel = Style.enableTopPanel
		previousPopupDecorator = Style.popupDecorator
		Style.popupDecorator = popupDecoratorComp
		Style.enableTopPanel = false
		Style.menuPanelTabsWidth = 600
		Events.subscribeEvent("MenuWidthChanged", testCase.onMenuWidth)
		Events.subscribeEvent("MenuTabsHeightChanged", testCase.onTabsHeight)
	}

	function cleanup(){
		Events.unSubscribeEvent("MenuWidthChanged", testCase.onMenuWidth)
		Events.unSubscribeEvent("MenuTabsHeightChanged", testCase.onTabsHeight)
		Style.menuPanelTabsWidth = previousTabsWidth
		Style.enableTopPanel = previousTopPanel
		Style.popupDecorator = previousPopupDecorator
		NavigationController.clear()
	}

	function openWindow(pageIds, properties){
		let window = createTemporaryObject(windowComp, testCase.parent, properties)
		window.menu.userManagementAvailable = true
		window.menu.loggedIn = true
		let model = createTemporaryObject(modelComp, testCase)
		for (let i = 0; i < pageIds.length; ++i){
			let index = model.insertNewItem()
			model.setData("id", pageIds[i], index)
			model.setData("name", pageIds[i], index)
			model.setData("icon", "", index)
		}
		window.menu.model = model

		return window
	}

	function shownTabs(window, names){
		let result = []
		for (let i = 0; i < names.length; ++i){
			let tab = findChild(window.bar, names[i] + "Tab")
			if (tab && tab.visible){
				result.push(names[i])
			}
		}

		return result
	}

	function test_theBarReplacesThePanelOfANarrowWindow(){
		let window = openWindow(["Projects", "Orbit"], {})

		compare([window.menu.visible, window.bar.visible, window.bar.height], [false, true, Style.menuPanelTabsHeight])
		compare([testCase.menuWidth, testCase.tabsHeight], [0, Style.menuPanelTabsHeight])

		window.width = 900
		compare([window.menu.visible, window.bar.visible, window.bar.height], [true, false, 0])
		compare([testCase.menuWidth, testCase.tabsHeight], [window.menu.width, 0])

		window.width = 390
		compare([window.menu.visible, window.bar.visible, testCase.menuWidth], [false, true, 0])
	}

	function test_anApplicationThatDoesNotSetTheWidthKeepsThePanel(){
		Style.menuPanelTabsWidth = 0
		let window = openWindow(["Projects", "Orbit"], {})

		compare([window.menu.visible, window.bar.visible, window.bar.height], [true, false, 0])
	}

	function test_thePageStaysOpenWhenTheWidthChanges(){
		let window = openWindow(["Projects", "Orbit"], {})
		let orbitTab = findChild(window.bar, "OrbitTab")
		// The bar lays its entries out with the next frame
		tryVerify(function(){ return orbitTab.x > 0 })
		mouseClick(orbitTab)
		compare([window.menu.activePageId, orbitTab.selected], ["Orbit", true])

		window.width = 900
		window.menu.setActivePage("Projects")
		window.width = 390
		compare([findChild(window.bar, "ProjectsTab").selected, findChild(window.bar, "OrbitTab").selected], [true, false])
	}

	function test_pagesWithoutRoomAreUnderMore(){
		let pages = ["A", "B", "C", "D", "E", "F"]
		let window = openWindow(pages, {"width": 4 * Style.buttonWidthXL})
		compare(shownTabs(window, pages.concat(["MorePages", "Account"])), ["A", "B", "MorePages", "Account"])

		window.menu.setActivePage("E")
		verify(findChild(window.bar, "MorePagesTab").selected)

		// What waits on a page under "More" is told by "More"
		Events.sendEvent("UpdatePageVisualStatus", {"id": "F", "badge": "3"})
		verify(findChild(window.bar, "MorePagesTab").badge !== "")

		window.width = 8 * Style.buttonWidthXL - 1
		compare(shownTabs(window, pages.concat(["MorePages", "Account"])), pages.concat(["Account"]))
	}

	// A finger taps the row at once: no movement over the menu comes before it
	function test_aPageUnderMoreIsOpenedWithOneTap(){
		let view = createTemporaryObject(dialogViewComp, testCase.parent)
		let window = openWindow(["A", "B", "C", "D", "E", "F"], {"width": 4 * Style.buttonWidthXL})
		findChild(window.bar, "MorePagesTab").clicked()

		tryVerify(function(){ return findChild(view, "PopupItem_E") !== null })
		let row = findChild(view, "PopupItem_E")
		tryVerify(function(){ return row.width > 0 && row.mapToItem(null, 0, 0).y > 0 })
		mouseClick(row)

		tryCompare(window.menu, "activePageId", "E")
		tryCompare(ModalDialogManager, "count", 0)
	}

	// Without accounts the settings have no menu to stand in
	function test_theSettingsStandInTheBarWithoutAccounts(){
		let window = openWindow(["A"], {})
		compare(shownTabs(window, ["A", "Preference", "Account"]), ["A", "Account"])

		window.menu.userManagementAvailable = false
		compare(shownTabs(window, ["A", "Preference", "Account"]), ["A", "Preference"])
	}
}
