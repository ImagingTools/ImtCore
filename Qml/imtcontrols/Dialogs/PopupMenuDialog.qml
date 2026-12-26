import QtQuick 2.12
import Qt5Compat.GraphicalEffects 6.0
import QtGraphicalEffects 1.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0

ControlBase {
	id: popupMenuContainer;
	objectName: "PopupMenuDialog"
	
	width: itemWidth;
	heightFromDecorator: true;
	
	decorator: Style.popupDecorator;
	
	property var model;
	
	// Main dialog manager reference
	property Item root: null;

	// For closing in Main dialog manager
	property string uuid: ""
	
	property int itemWidth: Style.sizeHintXXS;
	// Compact rows and a small radius, as VS Code menus.
	property int itemHeight: Style.controlHeightS + Style.spacingXS;
	property int radius: Style.radiusM;
	property int shownItemsCount: 5;
	
	property int textSize: Style.fontSizeM;
	property string fontColor: Style.textColor;
	
	property string color: Style.baseColor;

	property bool hasShadow: true;
	property bool hiddenBackground: true;
	property bool visibleScrollBar: true;
	property bool moveToEnd: false;
	property int moveToIndex: -1;
	
	property var contentY: decorator_ ? decorator_.contentY : null;
	
	property bool forceFocus: false;
	// Off while another menu opened over this one takes the keys
	property bool shortcutsEnabled: true;
	property bool centered: false;
	property bool isUpwards: false;
	
	// The current index of the delegate that the focus is on
	property int selectedIndex: -1;
	property bool hoverBlocked: true;
	
	// The names without an icon stand under the names with one
	property bool hasIcons: false;
	readonly property int iconlessLeftMargin: Style.marginM + Style.iconSizeS + Style.marginM / 2;

	onModelChanged: {
		popupMenuContainer.updateHasIcons();
	}

	// ID for display in combo box delegates
	property string nameId: "name";

	property Component delegate: PopupMenuDelegate {
		width: popupMenuContainer.width;
		height: popupMenuContainer.itemHeight;
		
		text: model[popupMenuContainer.nameId];
		icon.source: model.icon === "" || model.icon == undefined ? "" :  enabled ? "../../../../" + Style.getIconPath(model.icon, Icon.State.On, Icon.Mode.Normal) :
														"../../../../" + Style.getIconPath(model.icon, Icon.State.Off, Icon.Mode.Disabled);
		contentLeftMargin: popupMenuContainer.hasIcons && !model.icon ? popupMenuContainer.iconlessLeftMargin : Style.marginM;
		enabled: model.isEnabled != null && model.isEnabled != undefined ? model.isEnabled : true;
		
		selected: popupMenuContainer.selectedIndex == model.index;
		
		onClicked: {
			let resultId = model.Id || model.id || "";
			
			popupMenuContainer.finished(resultId, model.index);
		}
		
		onEntered: {
			popupMenuContainer.selectedIndex = model.index;
		}
	}
	
	signal finished(string commandId, int index);
	signal started();
	
	// forShortcutEnter
	Component.onCompleted: {
		Events.subscribeEvent("AppSizeChanged", onAppSizeChanged);
	}
	
	Component.onDestruction: {
		Events.unSubscribeEvent("AppSizeChanged", onAppSizeChanged);
	}
	
	onFinished: {
		close();
	}
	
	function onAppSizeChanged(parameters){
		onBackgroundClicked();
	}
	
	function onBackgroundClicked(events){
		popupMenuContainer.finished('', -1);
	}
	
	function close(){
		if (root){
			root.closeDialog();
		}
	}
	
	function onEscape(){
		popupMenuContainer.finished('', -1);
	}
	
	// The model is a TreeItemModel, a list of SDL objects or a ListModel
	function getItemsCount(){
		return popupMenuContainer.model.getItemsCount ? popupMenuContainer.model.getItemsCount() : popupMenuContainer.model.count;
	}
	
	function getItemValue(key, index){
		if (popupMenuContainer.model.containsKey){
			return popupMenuContainer.model.containsKey(key, index) ? popupMenuContainer.model.getData(key, index) : undefined;
		}
		
		let row = popupMenuContainer.model.get(index);
		
		return row.item ? row.item["m_" + key] : row[key];
	}
	
	function updateHasIcons(){
		let hasIcons = false;
		if (popupMenuContainer.model && (popupMenuContainer.model.getItemsCount || popupMenuContainer.model.get)){
			for (let i = 0; i < getItemsCount() && !hasIcons; i++){
				hasIcons = !!getItemValue("icon", i);
			}
		}
		
		popupMenuContainer.hasIcons = hasIcons;
	}
	
	// Not a separator and not disabled
	function isSelectableItem(index){
		let isSeparator = getItemValue("id", index) === "" && getItemValue(popupMenuContainer.nameId, index) === "";
		
		return !isSeparator && getItemValue("isEnabled", index) !== false;
	}
	
	function moveSelection(step){
		let itemsCount = getItemsCount();
		let index = popupMenuContainer.selectedIndex + step;
		while (index >= 0 && index < itemsCount && !isSelectableItem(index)){
			index += step;
		}
		
		if (index >= 0 && index < itemsCount){
			popupMenuContainer.selectedIndex = index;
			popupMenuContainer.decorator_.contentYCorrection(step > 0);
		}
	}
	
	function onReturn(){
		if(popupMenuContainer.selectedIndex >= 0){
			let id = getItemValue("Id", popupMenuContainer.selectedIndex) || getItemValue("id", popupMenuContainer.selectedIndex) || "";
			
			popupMenuContainer.finished(id, popupMenuContainer.selectedIndex);
		}
	}
	
	function onKeyboardUp(){
		moveSelection(-1);
	}
	
	function onKeyboardDown(){
		moveSelection(1);
	}
	
	Shortcut {
		sequence: "Escape";
		enabled: popupMenuContainer.visible && popupMenuContainer.shortcutsEnabled;
		onActivated: {
			popupMenuContainer.onEscape();
		}
	}
	
	// Tab closes the menu: the focus stays outside of it and would walk through the page behind
	Shortcut {
		sequence: "Tab";
		enabled: popupMenuContainer.visible && popupMenuContainer.shortcutsEnabled;
		onActivated: {
			popupMenuContainer.onEscape();
		}
	}
	
	Shortcut {
		sequence: "Shift+Tab";
		enabled: popupMenuContainer.visible && popupMenuContainer.shortcutsEnabled;
		onActivated: {
			popupMenuContainer.onEscape();
		}
	}
	
	Shortcut {
		sequence: "Return";
		enabled: popupMenuContainer.visible && popupMenuContainer.shortcutsEnabled;
		onActivated: {
			popupMenuContainer.onReturn();
		}
	}
	
	Shortcut {
		sequence: "Up";
		enabled: popupMenuContainer.visible && popupMenuContainer.shortcutsEnabled;
		onActivated: {
			popupMenuContainer.onKeyboardUp();
		}
	}
	
	Shortcut {
		sequence: "Down";
		enabled: popupMenuContainer.visible && popupMenuContainer.shortcutsEnabled;
		onActivated: {
			popupMenuContainer.onKeyboardDown();
		}
	}
}


