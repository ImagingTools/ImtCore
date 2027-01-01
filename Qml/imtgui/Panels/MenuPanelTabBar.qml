// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0

/*!
	\qmltype MenuPanelTabBar
	\inqmlmodule imtgui
	\brief The pages of a MenuPanel as a bar at the bottom of a narrow window, with the account as the last entry.

	The MenuPanel stays the owner of the pages and of the selected page; it decides with Style.menuPanelTabsWidth when
	the bar takes its place (MenuPanel::tabsMode). Pages without room are listed under "More".

	The height is sent with the event "MenuTabsHeightChanged" for applications that place their own content over the pages.
*/
Rectangle {
	id: tabBar;

	objectName: "MenuPanelTabBar";

	property Item menuPanel: null;

	readonly property bool shown: tabBar.menuPanel !== null && tabBar.menuPanel.tabsMode && tabBar.menuPanel.hasContent;
	readonly property int pagesCount: tabBar.shown ? tabBar.menuPanel.pagesCount : 0;

	readonly property Item accountPanel: tabBar.menuPanel ? tabBar.menuPanel.accountPanel : null;
	readonly property bool accountVisible: tabBar.shown && tabBar.menuPanel.loggedIn && tabBar.menuPanel.userManagementAvailable;
	// With an account the settings are in its menu
	readonly property bool settingsVisible: tabBar.shown && tabBar.menuPanel.settingsAvailable && !tabBar.accountVisible;

	readonly property int ownEntriesCount: tabBar.accountVisible || tabBar.settingsVisible ? 1 : 0;
	readonly property int capacity: Math.max(3, Math.floor(tabBar.width / Style.buttonWidthXL));
	readonly property bool moreVisible: tabBar.pagesCount + tabBar.ownEntriesCount > tabBar.capacity;
	readonly property int shownPagesCount: tabBar.moreVisible ? tabBar.capacity - tabBar.ownEntriesCount - 1 : tabBar.pagesCount;
	readonly property int entriesCount: tabBar.shownPagesCount + tabBar.ownEntriesCount + (tabBar.moreVisible ? 1 : 0);
	readonly property real entryWidth: tabBar.entriesCount > 0 ? tabBar.width / tabBar.entriesCount : 0;

	height: tabBar.shown ? Style.menuPanelTabsHeight : 0;
	visible: tabBar.shown;
	color: Style.menuPanelBackgroundColor;

	onHeightChanged: {
		Events.sendEvent("MenuTabsHeightChanged", tabBar.height);
	}

	function getIcon(icon, isSelected){
		return "../../../" + Style.getIconPath(icon, Icon.State.On, isSelected ? Icon.Mode.Selected : Icon.Mode.Normal);
	}

	// A page under "More" must not hide that something waits on it
	function getHiddenBadge(revision){
		for (let i = tabBar.shownPagesCount; i < tabBar.pagesCount; i++){
			if (tabBar.menuPanel.getBadge(tabBar.menuPanel.model.getData("id", i)) !== ""){
				return "•";
			}
		}

		return "";
	}

	function openMore(){
		morePagesModel.clear();
		for (let i = tabBar.shownPagesCount; i < tabBar.pagesCount; i++){
			morePagesModel.append({
				"id": tabBar.menuPanel.model.getData("id", i),
				"name": tabBar.menuPanel.model.getData("name", i),
				"icon": tabBar.menuPanel.model.getData("icon", i)
			});
		}

		ModalDialogManager.openDialog(morePagesComp, {"model": morePagesModel});
	}

	// The menu of the account opens over its entry of the bar
	Binding {
		target: tabBar.menuPanel;
		property: "accountAnchor";
		value: accountButton;
	}

	// Outside the entries: Qt 6.12 creates a decorator from inside an entry too early, without the ids of this file
	Component {
		id: tabDecoratorComp;

		MenuPanelTabDecorator {}
	}

	Row {
		id: entries;

		anchors.fill: parent;

		Repeater {
			id: pagesRepeater;

			model: tabBar.shown ? tabBar.menuPanel.pagesModel : 0;

			delegate: MenuPanelButton {
				id: pageButton;

				objectName: model["id"] + "Tab";

				property string pageId: model["id"];

				decorator: tabDecoratorComp;
				width: tabBar.entryWidth;
				height: tabBar.height;
				visible: model.index < tabBar.shownPagesCount;

				text: model["name"];
				badge: tabBar.menuPanel.badgesRevision >= 0 ? tabBar.menuPanel.getBadge(model["id"]) : "";
				selected: tabBar.menuPanel.activePageIndex === model.index;
				iconSource: tabBar.getIcon(model["icon"], pageButton.selected);

				onClicked: {
					tabBar.menuPanel.choosePage(pageButton.pageId, pageButton.selected);
				}
			}
		}

		MenuPanelButton {
			id: moreButton;

			objectName: "MorePagesTab";

			decorator: tabDecoratorComp;
			width: tabBar.entryWidth;
			height: tabBar.height;
			visible: tabBar.moreVisible;

			text: qsTr("More");
			badge: moreButton.visible ? tabBar.getHiddenBadge(tabBar.menuPanel.badgesRevision) : "";
			selected: moreButton.visible && tabBar.menuPanel.activePageIndex >= tabBar.shownPagesCount;
			iconSource: tabBar.getIcon("Icons/More", false);

			onClicked: {
				tabBar.openMore();
			}
		}

		MenuPanelButton {
			id: settingsButton;

			objectName: "PreferenceTab";

			decorator: tabDecoratorComp;
			width: tabBar.entryWidth;
			height: tabBar.height;
			visible: tabBar.settingsVisible;

			text: qsTr("Settings");
			iconSource: tabBar.getIcon("Icons/Settings", false);

			onClicked: {
				Events.sendEvent("ShowPreferencePage");
			}
		}

		MenuPanelButton {
			id: accountButton;

			objectName: "AccountTab";

			readonly property int waitingCount: !tabBar.accountPanel || !AuthorizationController.tenantsEnabled ? 0
				: tabBar.accountPanel.personalPendingCount + AuthorizationController.pendingInvitationsCount;

			decorator: tabDecoratorComp;
			width: tabBar.entryWidth;
			height: tabBar.height;
			visible: tabBar.accountVisible;

			text: qsTr("Profile");
			badge: accountButton.waitingCount > 0 ? String(accountButton.waitingCount) : "";
			iconSource: tabBar.getIcon("Icons/Account", false);

			onClicked: {
				if (tabBar.accountPanel && tabBar.accountPanel.enabled){
					tabBar.accountPanel.openMenu();
				}
			}
		}
	}

	Rectangle {
		anchors.top: parent.top;
		anchors.left: parent.left;
		anchors.right: parent.right;

		height: 1;
		opacity: 0.5;
		color: Style.borderColor;
	}

	ListModel {
		id: morePagesModel;
	}

	Component {
		id: morePagesComp;

		PopupMenuDialog {
			id: morePagesDialog;

			itemHeight: Style.controlHeightL;
			shownItemsCount: Math.max(1, Math.floor((tabBar.parent.height - tabBar.height - 2 * Style.marginM) / Style.controlHeightL));
			isUpwards: true;

			Component.onCompleted: {
				morePagesDialog.place();
			}

			onHeightChanged: {
				morePagesDialog.place();
			}

			function place(){
				let point = moreButton.mapToItem(null, moreButton.width, 0);
				morePagesDialog.x = Math.max(Style.marginXS, point.x - morePagesDialog.width);
				morePagesDialog.y = Math.max(Style.marginXS, point.y - morePagesDialog.height - Style.marginXS);
			}

			onFinished: {
				if (commandId !== ""){
					tabBar.menuPanel.choosePage(commandId, tabBar.menuPanel.activePageId === commandId);
				}
			}
		}
	}
}
