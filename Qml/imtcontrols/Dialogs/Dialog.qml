import QtQuick 2.12

import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0

ControlBase {
	id: dialogContainer;
	objectName: "Dialog"

	width: decorator_ ? decorator_.width : (contentWithoutDecorator.item ? contentWithoutDecorator.item.width : 0)
	height: decorator_ ? decorator_.height : (contentWithoutDecorator.item ? contentWithoutDecorator.item.height : 0)

	decorator: Style.dialogDecorator;
	property var decoratorItem: null;

	property string title;
	property string bodySource;
	property string topPanelSource;
	property bool forceFocus: true;

	property bool centered: true;
	property bool pinned: false;
	// The app logo in the title bar.
	property bool hasIcon: true;
	property bool modal: false;

	// For closing in Main dialog manager
	property string uuid: ""
	// Main dialog manager reference
	property Item root: null;

	property Item rootItem: null;
	property var dialogManagerView: parentWindow ? parentWindow.dialogManagerView : undefined;
	property int modality: Qt.ApplicationModal //Qt.ApplicationModal, Qt.WindowModal, Qt.NonModal
	property var parentWindow: null

	property ListModel buttonsModel: ListModel{};
	property int buttonsModelCount: buttonsModel.count;
	property int notClosingButtons;
	property int buttonIds: 0;//81920;

	property string backgroundColor: Style.dialogBackgroundColor;
	property int radius: Style.radiusL;

	property bool canMove: true;
	property bool canResize: false;
	property bool decoratorVisible: !decorator_ ? true: decorator_.visible;
	property bool escapeEnabled: true;
	// Stays usable while the application is paused by a lost connection, see ModalDialogManager.suspended
	property bool availableWhileSuspended: false;

	property bool closeAfterPause: false;
	property int displayDuration: 2000;

	property Component topPanelComp: Style.topPanelDialogDecorator;
	property Component topPanelDefault: Component{TopPanelDialog{}};
	property Component contentComp: null;
	property Component selfComp: null;

	property Item topPanel: null;
	property Item contentItem: null;
	property Item bodyItem: null;
	property Item buttons: null;

	property alias focusTargetList: dialogFocusManager.targetList
	property alias focusManagerButtonsModel: dialogFocusManager.buttonsModel
	property alias focusManagerEnabled: dialogFocusManager.enabled

	signal finished(int buttonId);
	signal started();
	signal localizationChanged(string language);

	signal accepted();
	signal canceled();
	signal applied();
	signal closed();
	
	LocalizationEvent {
		onLocalizationChanged: {
			dialogContainer.onLocalizationChanged(langId)
		}
	}

	// The body is made by the decorator. A style without a dialog decorator still gets it here,
	// so contentItem is never left empty
	Loader {
		id: contentWithoutDecorator

		active: !dialogContainer.decorator
		sourceComponent: dialogContainer.contentComp

		onLoaded: {
			if (contentWithoutDecorator.item.rootItem !== undefined){
				contentWithoutDecorator.item.rootItem = dialogContainer
			}
			dialogContainer.contentItem = contentWithoutDecorator.item
			dialogContainer.bodyItem = contentWithoutDecorator.item
		}
	}

	DialogFocusManager{
		id: dialogFocusManager
		buttonsModel: dialogContainer.buttonsModel
		dialog: dialogContainer
		enabled: false
	}

	// variant: "primary" | "danger" | "default"; empty lets DialogButtons pick it from the button id.
	function addButton(id, name, enabled, active, variant){
		if (enabled == undefined){
			enabled = true
		}
		if(active == undefined){
			active = false
		}
		if (variant == undefined){
			variant = ""
		}

		buttonsModel.append({id: id, name:name, enabled: enabled, active: active, variant: variant})
	}

	function setButtonVariant(id, variant){
		for(let i = 0; i < buttonsModel.count; i++){
			if (buttonsModel.get(i).id === id){
				buttonsModel.setProperty(i, "variant", variant);
				break;
			}
		}
	}

	function setButtonActive(buttonIdArg){
		for(let i = 0; i < buttonsModel.count; i++){
			buttonsModel.setProperty(i, "active", buttonsModel.get(i).id == buttonIdArg)
		}
	}

	function insertButton(id, name, enabled, index){
		buttonsModel.insert(index, {id: id, name:name, enabled: enabled, active: false, variant: ""})
	}

	function removeButton(id){
		for(let i = 0; i < buttonsModel.count; i++){
			let buttonId = buttonsModel.get(i).id;
			if (buttonId === id){
				buttonsModel.remove(i);
				break;
			}
		}
	}

	function clearButtons(){
		buttonsModel.clear();
	}

	function setButtonName(id, name){
		for(let i = 0; i < buttonsModel.count; i++){
			let buttonId = buttonsModel.get(i).id;
			if (buttonId === id){
				buttonsModel.setProperty(i, "name", name);
				break;
			}
		}
	}
	
	function buttonIsEnabled(buttonId){
		for(let i = 0; i < buttonsModel.count; i++){
			let id = buttonsModel.get(i).id
			if (buttonId === id){
				return buttonsModel.get(i).enabled
			}
		}
		
		return false
	}

	function setButtonEnabled(id, enabled){
		for(let i = 0; i < buttonsModel.count; i++){
			let buttonId = buttonsModel.get(i).id;
			if (buttonId === id){
				buttonsModel.setProperty(i, "enabled", enabled);
				if(!enabled){
					buttonsModel.setProperty(i, "active", enabled);
				}
				break;
			}
		}
	}

	function onLocalizationChanged(language){
		dialogContainer.localizationChanged(language);
	}

	onRootChanged: {
		if (root){
			if(root.backgroundItem){
				root.backgroundItem.opacity = 0.4;
			}
			if(dialogContainer.closeAfterPause){
				if(!closeAnim.running){
					closeAnim.start();
				}
			}
		}
	}

	onFinished: {
		if (dialogContainer.root){
			if(!(dialogContainer.notClosingButtons & buttonId)){
				if(dialogContainer.selfComp){
					dialogContainer.root.closeByComp(dialogContainer.selfComp, dialogContainer.parentWindow);
				}
				// Itself, also when another dialog stands above it
				else if (dialogContainer.parentWindow || !dialogContainer.root.closeByUuid(dialogContainer.uuid)){
					dialogContainer.root.closeDialog(undefined, dialogContainer.parentWindow);
				}
			}
		}
	}

	onAccepted: {
		finished(Enums.ok)
	}
	onCanceled: {
		finished(Enums.cancel)
	}

	function decoratorChangedFunc(){
		decoratorChangedFuncBase();

		if(decorator_){
			if(decorator_.accepted !==undefined){
				decorator_.accepted.connect(dialogContainer.accepted);
			}
			if(decorator_.rejected !==undefined){
				decorator_.rejected.connect(dialogContainer.canceled);
			}
			if(decorator_.applied !==undefined){
				decorator_.applied.connect(dialogContainer.applied);
			}

		}
	}

	onButtonsModelChanged: {
		setButtonIds();
	}

	onButtonsModelCountChanged: {
		setButtonIds();
	}

	function setButtonIds(){
		if(!buttonsModel){
			return;
		}
		let buttonIds = 0;
		for(let i = 0; i < dialogContainer.buttonsModel.count; i++){
			let id = dialogContainer.buttonsModel.get(i).id;
			if(i == 0){
				buttonIds = id;
			}
			else {
				buttonIds = buttonIds | id;
			}
		}

		dialogContainer.buttonIds = buttonIds;
	}

	Shortcut {
		sequence: "Escape";
		enabled: dialogContainer.escapeEnabled;
		onActivated: {
			dialogContainer.finished(Enums.cancel)
		}
	}

	PauseAnimation {
		id: closeAnim;

		duration: dialogContainer.displayDuration;
		onFinished: {
			if(dialogContainer.root){
				dialogContainer.closed()
				if(dialogContainer.selfComp){
					dialogContainer.root.closeByComp(dialogContainer.selfComp, dialogContainer.parentWindow);
				}
				else {
					dialogContainer.root.closeDialog(undefined, dialogContainer.parentWindow);
				}

			}
		}
	}

	ResizeItem{
		anchors.fill: dialogContainer;

		visible: dialogContainer.canResize;

		targetItem: dialogContainer;
		globalParent: dialogContainer.dialogManagerView ? dialogContainer.dialogManagerView : ModalDialogManager.activeView
		onSizeChanged: {
			if(dialogContainer.contentItem){
				if(deltaWidth !== 0){
					dialogContainer.contentItem.width += deltaWidth;
				}
				if(deltaHeight !== 0){
					dialogContainer.contentItem.height += deltaHeight;
				}
			}
		}
	}

}
