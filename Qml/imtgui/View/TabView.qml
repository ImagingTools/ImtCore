import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0

Item {
	id: root;

	property ListModel tabModel: ListModel {
		dynamicRoles: true;
	}

	property alias currentIndex: tabPanel.selectedIndex;
	property alias closable: tabPanel.isCloseEnable;

	property int mainMargin: Style.marginM;
	property bool tabVisible: true
	// Page body behind tab content. Optional override for host surfaces that use
	// Style.baseColor (defaults keep the global MultiDoc look unchanged).
	property color contentColor: Style.baseColor
	// Tab strip surface. Default = Style.tabPanelBackgroundColor (global theme).
	property color tabPanelColor: Style.tabPanelBackgroundColor
	// Optional per-instance tab chrome; default is the global Style.tabPanelDecorator.
	property alias tabDelegateDecorator: tabPanel.tabDelegateDecorator

	signal tabLoaded(int index, string tabId, var tabItem);
	signal tabClicked(var mouse, var tabItem, int index);
	signal startTabContentLoading(string tabId);
	signal stopTabContentLoading(string tabId);

	onStartTabContentLoading: {
		tabPanel.startTabContentLoading(tabId);
	}

	onStopTabContentLoading: {
		tabPanel.stopTabContentLoading(tabId);
	}

	function clear(){
		tabModel.clear();
	}

	// contentComp (optional) replaces the icon and the title of the tab, see TabDelegate.contentComp
	function addTab(tabId, tabName, tabComp, icon, description, waitName, pinned, contentComp){
		if (!waitName){
			waitName = false;
		}
		if (!pinned){
			pinned = false;
		}
		if (!contentComp){
			contentComp = null;
		}

		tabModel.append({id: tabId, name: tabName, sourceComponent: tabComp, icon: icon, description: description, waitName: waitName, pinned: pinned, loading: false, dirty: false, contentComp: contentComp})
	}

	// Unsaved changes: the tab shows a dot in place of its close button, as in VS Code.
	function setTabDirty(tabId, dirty){
		let index = getIndexById(tabId);
		if (index < 0){
			return;
		}

		tabModel.setProperty(index, "dirty", dirty);
	}

	// Shows a skeleton in place of the tab title until the tab content is ready.
	function setTabLoading(tabId, loading){
		let index = getIndexById(tabId);
		if (index < 0){
			return;
		}

		tabModel.setProperty(index, "loading", loading);
	}

	function removeTab(tabId){
		let index = getIndexById(tabId);
		if (index >= 0){
			tabModel.remove(index);
		}

		if (index <= currentIndex && index > 0){
			currentIndex--;
		}
	}

	function getTabById(tabId){
		let index = getIndexById(tabId);
		if (index >= 0){
			return getTabByIndex(index);
		}

		return null;
	}

	function setTabDescription(tabId, description){
		let index = getIndexById(tabId);
		if (index < 0){
			return;
		}

		tabModel.setProperty(index, "description", description);
	}

	// Rekeys a tab, e.g. a placeholder opened before the server assigned the document id.
	function setTabId(tabId, newTabId){
		let index = getIndexById(tabId);
		if (index < 0){
			return;
		}

		tabModel.setProperty(index, "id", newTabId);
	}

	function setTabIcon(tabId, icon){
		let index = getIndexById(tabId);
		if (index < 0){
			return;
		}

		tabModel.setProperty(index, "icon", icon);
	}

	function setTabName(tabId, name){
		let index = getIndexById(tabId);
		if (index < 0){
			return;
		}

		tabModel.setProperty(index, "name", name);
	}

	function getTabName(tabId){
		let index = getIndexById(tabId);
		if (index < 0){
			return "";
		}

		return tabModel.get(index).name;
	}

	function getTabByIndex(index){
		if (index < 0 || bodyRepeater.count <= index){
			return null;
		}

		let loaderItem = bodyRepeater.itemAt(index)
		return loaderItem.item;
	}

	function getIndexById(tabId){
		for (let i = 0; i < tabModel.count; i++){
			let id = tabModel.get(i).id;
			if (id === tabId){
				return i;
			}
		}

		return -1;
	}

	function getTabIdByIndex(index){
		if (index < 0 || index >= tabModel.count){
			return "";
		}

		return tabModel.get(index).id;
	}

	function onCloseTab(index){
		let tabId = getTabIdByIndex(index);
		removeTab(tabId);
	}

	TabPanel {
		id: tabPanel;
		anchors.top: parent.top;
		anchors.left: parent.left;
		anchors.right: parent.right;
		// Not the panel's own width, which briefly follows its implicit width and loops through the chevrons.
		maxWidth: root.width;
		model: root.tabModel;
		isCloseEnable: false
		clip: true;
		visible: root.tabVisible
		color: root.tabPanelColor
		onRightClicked: {
			if (tabPanel.selectedIndex < root.tabModel.count - 1){
				tabPanel.selectedIndex++;
			}
		}

		onLeftClicked: {
			if (tabPanel.selectedIndex > 0){
				tabPanel.selectedIndex--;
			}
		}

		onTabClicked: {
			root.tabClicked(mouse, tabItem, index);
		}

		onCloseItem: {
			root.onCloseTab(index);
		}
	}

	Rectangle {
		id: bodyTab;
		z: 5;
		anchors.left: parent.left;
		anchors.top: tabPanel.bottom;
		anchors.bottom: parent.bottom;
		anchors.right: parent.right;
		color: root.contentColor;

		Repeater {
			id: bodyRepeater;
			anchors.fill: parent;
			model: root.tabModel;
			delegate: PageLoader {
				id: bodyLoader;
				anchors.fill: parent;
				sourceComponent: model.sourceComponent;
				current: tabPanel.selectedIndex == model.index;

				onLoaded: {
					root.tabLoaded(model.index, model.id, item);
				}

				onStatusChanged: {
					if (status === Loader.Error){
						console.error("Unable to load component: ", bodyLoader.source);
					}
				}
			}
		}
	}
}
