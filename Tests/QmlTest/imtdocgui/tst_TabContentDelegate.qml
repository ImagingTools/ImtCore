import QtQuick 2.12
import QtTest 1.12
import Acf 1.0
import imtcontrols 1.0
import imtgui 1.0
import imtdocgui 1.0

// The tab of a fixed view can show its own content in place of the icon and the title
Item {
	id: root

	width: 800
	height: 400

	Component {
		id: viewComp

		Item {
		}
	}

	Component {
		id: contentComp

		Rectangle {
			id: tabContent

			property Item tabItem: null
			readonly property string shownId: tabContent.tabItem ? tabContent.tabItem.tabId : ""
			readonly property string shownName: tabContent.tabItem ? tabContent.tabItem.text : ""
			readonly property bool shownSelected: tabContent.tabItem ? tabContent.tabItem.selected : false

			objectName: "TabContent"
			width: 120
			height: 10
		}
	}

	// A content that does not need its tab
	Component {
		id: plainContentComp

		Rectangle {
			objectName: "TabContent"
			width: 30
			height: 10
		}
	}

	Component {
		id: workspaceComp

		MultiDocWorkspaceView {
			anchors.fill: parent

			documentManager: DocumentService {
			}

			tabDelegateDecorator: Component {
				TabPanelDecorator {
				}
			}
		}
	}

	TestCase {
		id: testCase

		name: "TabContentDelegate"
		when: windowShown

		function createWorkspace(tabContentComp){
			let workspace = createTemporaryObject(workspaceComp, root)
			workspace.addFixedView(viewComp, "List", "list", true, true)
			workspace.addFixedView(viewComp, "Search", "search", false, false, "", tabContentComp)

			return workspace
		}

		function tabViewOf(workspace){
			for (let i = 0; i < workspace.children.length; i++){
				if (workspace.children[i].getIndexById !== undefined){
					return workspace.children[i]
				}
			}

			return null
		}

		function tabOf(workspace, tabId){
			let tab = null
			tryVerify(function(){
				tab = findChild(workspace, "Tab" + tabViewOf(workspace).getIndexById(tabId))
				return tab !== null
			}, 1000, "The tab is created")

			return tab
		}

		function test_contentReplacesTitle(){
			let workspace = createWorkspace(contentComp)
			let decorator = tabOf(workspace, "search").decorator_
			let content = findChild(decorator, "TabContent")

			verify(content !== null)
			verify(content.visible)
			verify(decorator.showCustomContent)
			compare(content.shownId, "search")
			compare(content.shownName, "Search")
			compare(content.width, 120, "The content sets its own width")
			verify(decorator.width > 120 && decorator.width < 200, "Only the close button is next to the content")
		}

		function test_contentFollowsTab(){
			let workspace = createWorkspace(contentComp)
			let content = findChild(tabOf(workspace, "search"), "TabContent")
			verify(!content.shownSelected)

			workspace.setDocumentName("search", "Other")
			workspace.setCurrentTabIndex(1)

			compare(content.shownName, "Other")
			verify(content.shownSelected)
		}

		function test_contentWithoutTabItem(){
			failOnWarning(/tabItem/)

			let workspace = createWorkspace(plainContentComp)

			verify(findChild(tabOf(workspace, "search"), "TabContent").visible)
		}

		function test_loadingHidesContent(){
			let workspace = createWorkspace(contentComp)
			let content = findChild(tabOf(workspace, "search"), "TabContent")

			tabViewOf(workspace).setTabLoading("search", true)
			verify(!content.visible)

			tabViewOf(workspace).setTabLoading("search", false)
			verify(content.visible)
		}

		function test_tabWithContentIsClosed(){
			let workspace = createWorkspace(contentComp)
			workspace.setCurrentTabIndex(1)
			let tab = tabOf(workspace, "search")
			let closeButton = findChild(tab, "CloseButton")

			verify(closeButton.visible && closeButton.enabled)
			tryVerify(function(){ return closeButton.mapToItem(tab, 0, 0).x > 120 }, 1000, "The button is laid out after the content")
			mouseClick(closeButton)

			compare(tabViewOf(workspace).getIndexById("search"), -1)
		}

		function test_defaultContent(){
			let workspace = createWorkspace()

			verify(!tabOf(workspace, "list").decorator_.showCustomContent)
			verify(!tabOf(workspace, "search").decorator_.showCustomContent)
			compare(findChild(tabOf(workspace, "search"), "TabContent"), null)
		}
	}
}
