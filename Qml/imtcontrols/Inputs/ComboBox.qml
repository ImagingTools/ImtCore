import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0


ControlBase {
	id: comboBoxContainer;
	objectName: "ComboBox"

	decorator: Style.comboBoxDecorator

	property var model: 0;

	property color borderColor: comboBoxContainer.activeFocus ? Style.iconColorOnSelected : Style.inputBorderColor;
	property color backgroundColor: changeable ? Style.inputBackgroundColor : Style.alternateBaseColor;

	// ID for display in combo box delegates
	property string nameId: "name";
	// ID of model value to be displayed in the list (containing possible SDL prefix)
	property string displayId: nameId;

	property string currentText;
	property string placeHolderText: "";
	property string compMainColor: "transparent";
	property string compSelectedColor: Style.selectedColor;
	property string fontColor: Style.textColor;
	property string fontColorTitle: fontColor;

	property bool changeable: true;
	property bool isColor: false;
	property bool textCentered: false;
	property bool hiddenBackground: true;

	property bool openST: false;
	property bool visibleScrollBar: true;
	property bool visibleIcon: true;
	property bool moveToEnd: false;
	property bool hoverBlocked: true;
	property bool isOpen: false;

	property int currentIndex: -1;
	property int shownItemsCount: 5;
	property int moveToIndex: currentIndex;
	property int radius: Style.comboBoxRadius;
	property int contentLeftMargin: Style.marginM;
	property int textSize: Style.fontSizeM;
	property int itemHeight: Style.controlHeightS + Style.spacingXS;

	property real contentY;

	// Reference to current \c popupMenuComp object instance
	property var popup: null;

	property alias containsMouse: cbMouseArea.containsMouse;
	property alias mouseArea: cbMouseArea;
	property alias tooltipText: tooltip.text;
	property alias tooltipItem: tooltip;

	signal accepted();
	signal activated();
	signal highlighted(int index);

	signal clicked();
	signal finished(string itemId, int index);

	property Component delegate: Component {PopupMenuDelegate{
			objectName: text.replace(/\s/g, '')
			width: comboBoxContainer.width;
			height: comboBoxContainer.itemHeight;
			contentLeftMargin: comboBoxContainer.contentLeftMargin;

			highlighted: comboBoxContainer.currentIndex == model.index
			text: model.item ? model.item[comboBoxContainer.displayId] : model[comboBoxContainer.displayId]

			selected: comboBoxContainer.popup ? comboBoxContainer.popup.selectedIndex == model.index : false;

			onClicked: {
				if (comboBoxContainer.popup){
					let resultId = model.Id || model.id || model.item.m_id || "";
					comboBoxContainer.popup.finished(resultId, model.index)
				}
			}

			onEntered: {
				if (comboBoxContainer.popup){
					comboBoxContainer.popup.selectedIndex = model.index;
				}
			}
		}
	}

	onModelChanged: {
		if (!comboBoxContainer.model){
			return;
		}

		updateText()
	}

	function updateText(){
		if (!comboBoxContainer.model || typeof comboBoxContainer.model.containsKey !== "function") return;
		comboBoxContainer.displayId = model.containsKey('m_' + nameId, 0) ? 'm_' + nameId : nameId;
		if (comboBoxContainer.currentIndex >= 0 && comboBoxContainer.model.containsKey(comboBoxContainer.displayId, comboBoxContainer.currentIndex)){
			comboBoxContainer.currentText = comboBoxContainer.model.getData(comboBoxContainer.displayId, comboBoxContainer.currentIndex);
		}
	}

	Connections {
		target: comboBoxContainer.model || null
		function onModelChanged(){
			comboBoxContainer.updateText()
		}
	}

	onCurrentIndexChanged: {
		if (!comboBoxContainer.model || comboBoxContainer.currentIndex < 0){
			comboBoxContainer.currentText = "";

			return;
		}

		if (comboBoxContainer.model.containsKey(comboBoxContainer.displayId, comboBoxContainer.currentIndex)){
			let name = comboBoxContainer.model.getData(comboBoxContainer.displayId, comboBoxContainer.currentIndex);
			comboBoxContainer.currentText = name;
		}
	}

	property Component popupMenuComp: Component {
		id: popupMenu;

		PopupMenuDialog {
			id: popup;

			opacity:  0;
			delegate: comboBoxContainer.delegate;
			width: comboBoxContainer.width;
			itemHeight: comboBoxContainer.itemHeight;
			radius: comboBoxContainer.radius;
			hiddenBackground: comboBoxContainer.hiddenBackground;
			textSize: comboBoxContainer.textSize;
			fontColor: comboBoxContainer.fontColor;
			shownItemsCount: comboBoxContainer.shownItemsCount;
			moveToEnd: comboBoxContainer.moveToEnd;
			moveToIndex: comboBoxContainer.moveToIndex;
			visibleScrollBar: comboBoxContainer.visibleScrollBar;
			selectedIndex: comboBoxContainer.currentIndex;

			onHeightChanged: {
				popup.setY();
			}

			function setY(){
				if(popup.height == 0){
					return
				}
				let point = comboBoxContainer.mapToItem(null, 0, comboBoxContainer.height)
				let y_ = point.y;
				// console.log("Y__", y_, popup.height, ModalDialogManager.activeView.height)
				if(y_ + popup.height > ModalDialogManager.activeView.height){
					popup.y = point.y - popup.height - comboBoxContainer.height;
					popup.isUpwards = true;
				}
				else {
					popup.y = point.y;
				}
				popup.opacity = 1;
			}

			onFinished: {
				if (index >= 0){
					comboBoxContainer.currentIndex = index;
				}

				comboBoxContainer.isOpen = false;

				// The popup holds focus while open; without this, whether it returns depends on JQML's focus batching.
				comboBoxContainer.forceActiveFocus();

				comboBoxContainer.finished(commandId, index)
			}

			onStarted: {
				comboBoxContainer.popup = popup;
			}
		}
	}

	function decoratorChangedFunc(){
		decoratorChangedFuncBase();

		bindCurrentIndex.target = decorator_
	}

	Binding {
		id: bindCurrentIndex;
		property: "currentIndex"
		value: comboBoxContainer.currentIndex;
	}

	function closePopupMenu(){
		if (comboBoxContainer.popup){
			comboBoxContainer.popup.close();
		}

		comboBoxContainer.isOpen = false;
	}

	function openPopupMenu(){
		// console.log("openPopupMenu", comboBoxContainer.model);
		let point = comboBoxContainer.mapToItem(null, 0, comboBoxContainer.height);
		ModalDialogManager.openDialog(popupMenuComp, {
										  "x":     point.x,
										  "model": comboBoxContainer.model,
										  "width": comboBoxContainer.width});

		comboBoxContainer.isOpen = true;
	}

	function onMouseAreaClicked(){
		if (!comboBoxContainer.model || !comboBoxContainer.changeable){
			return;
		}

		comboBoxContainer.focus = true;
		comboBoxContainer.forceActiveFocus();

		if (comboBoxContainer.model !== undefined && comboBoxContainer.model.getItemsCount() > 0){
			comboBoxContainer.openPopupMenu();
		}

		comboBoxContainer.clicked();
	}

	activeFocusOnTab: comboBoxContainer.changeable;

	// The keys that open a combo box; the open list takes the arrows, Enter and Escape itself.
	Keys.onPressed: {
		if (comboBoxContainer.isOpen){
			return;
		}

		if (event.key === Qt.Key_Space || event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Down){
			event.accepted = true;
			comboBoxContainer.onMouseAreaClicked();
		}
	}

	MouseArea {
		id: cbMouseArea;
		objectName: "MouseArea"

		anchors.fill: parent;
		hoverEnabled: true;

		cursorShape: comboBoxContainer.changeable ? Qt.PointingHandCursor : Qt.ArrowCursor;

		onClicked: {
			comboBoxContainer.onMouseAreaClicked()
		}

		onPressed: {
			if(tooltip.text !== ""){
				tooltip.closeTooltip();
			}
		}

		onPositionChanged: {
			if(tooltip.text !== ""){
				tooltip.show(mouseX, mouseY);
			}
		}

		onExited: {
			if(tooltip.text !== ""){
				tooltip.hide();
			}
		}
	}

	CustomTooltip{
		id: tooltip;

		fitToTextWidth: true;
	}

	Shortcut {
		sequence: "Alt+Down";
		enabled: !comboBoxContainer.isOpen && (comboBoxContainer.activeFocus) && comboBoxContainer.visible;
		onActivated: {
			comboBoxContainer.openPopupMenu();
		}
	}

	Shortcut {
		sequence: "Up";
		enabled: !comboBoxContainer.isOpen && comboBoxContainer.activeFocus && comboBoxContainer.visible;
		onActivated: {
			if(comboBoxContainer.model !==undefined && comboBoxContainer.model.getItemsCount() && comboBoxContainer.currentIndex > 0){
				comboBoxContainer.currentIndex--;
			}
		}
	}

	Shortcut {
		sequence: "Down";
		enabled: !comboBoxContainer.isOpen && comboBoxContainer.activeFocus && comboBoxContainer.visible;
		onActivated: {
			if(comboBoxContainer.model !==undefined && comboBoxContainer.model.getItemsCount() && comboBoxContainer.currentIndex < (comboBoxContainer.model.getItemsCount()-1)){
				comboBoxContainer.currentIndex++;
			}
		}
	}
}
