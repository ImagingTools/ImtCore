import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0

ControlBase {
	id: tabDelegate;
	objectName: "Tab" + model.index
	// The selected tab's concave corners reach over its neighbours.
	z: selected ? 1 : 0;

	property bool selected: tabPanel ? model.index === tabPanel.selectedIndex : false;
	property bool firstElement: model.index === 0;
	property bool lastElement: listView ? model.index === listView.count - 1 : false;
	property bool pinned: model.pinned ? model.pinned : false;
	property bool contentLoading: model.loading ? model.loading : false;
	property bool dirty: model.dirty ? model.dirty : false;
	property bool autoWidth: true;
	property bool isCloseEnable: true;

	property string tabId: model.id ? model.id : "";
	property string text: model.name ? model.name: "";
	property string description: model.description ? model.description : "";
	property string icon: model.icon ? model.icon : "";
	// Optional content of the tab in place of its icon and title. The background, the close button, the pin and the
	// loading state stay those of the decorator. The content sets its own width and gets this tab in its property
	// "tabItem", if it has one.
	property Component contentComp: model.contentComp ? model.contentComp : null;
	property int index: model.index;
	property int selectedIndex:  tabPanel ? tabPanel.selectedIndex : -1;

	property int maxWidth: 250;
	property int minWidth: Style.sizeHintBXS;

	property ListView listView: null;
	property Item tabPanel: null;
	property alias mouseArea: ma;

	decorator: Style.tabPanelDecorator

	widthFromDecorator: true;
	signal closeSignal;
	signal startContentLoading();
	signal stopContentLoading();

	Component.onCompleted: {
		if (model.waitName){
			startContentLoading();
		}
	}

	onTextChanged: {
		if (text !== ""){
			model.waitName = false;
			stopContentLoading();
		}
	}

	// The Tab stop is an element of its own: the delegate, a focus scope, would hand the focus on to its close button
	Item {
		id: tabFocus;

		anchors.fill: parent;
		z: 2;

		activeFocusOnTab: true;

		Keys.onPressed: {
			if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space){
				event.accepted = true;
				if (tabDelegate.tabPanel){
					tabDelegate.tabPanel.selectedIndex = model.index;
				}
			}
		}

		FocusRing {
			active: tabFocus.activeFocus;
		}
	}

	Connections {
		target: tabDelegate.tabPanel;

		function onStartTabContentLoading(tabId){
			if (model.id === tabId){
				tabDelegate.startContentLoading();
			}
		}

		function onStopTabContentLoading(tabId){
			if (model.id === tabId){
				tabDelegate.stopContentLoading();
			}
		}
	}

	MouseArea {
		id: ma;
		objectName: "MouseArea"

		anchors.fill: tabDelegate;
		cursorShape: containsMouse ? Qt.PointingHandCursor : Qt.ArrowCursor;
		hoverEnabled: true;
		acceptedButtons: Qt.LeftButton | Qt.RightButton;

		onClicked: {
			if (tabDelegate.tabPanel){
				tabDelegate.tabPanel.selectedIndex = model.index;
				tabDelegate.tabPanel.tabClicked(mouse, tabDelegate, model.index);
			}
		}
	}
}


