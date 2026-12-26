pragma Singleton

import QtQuick 2.12
import Acf 1.0
// import imtcontrols 1.0
import com.imtcore.imtqml 1.0
import QtQuick.Window 2.2

Item {
	id: container;
	
	property var backgroundItem: null;
	property Item activeView: null; // Active view for this Dialog Manager
	property Item topItem: null;
	// The roles are dynamic: a static model fixes the type of `Parameters` by the first dialog opened, and a dialog opened without parameters made the later ones (the popup of a combo box) lose theirs.
	property ListModel modalDialogModels: ListModel {dynamicRoles: true}
	property alias count: container.modalDialogModels.count;
	property var itemUuidList: []
	
	property var dialogCallback: ({})
	// The application is paused (the connection is lost): the dialogs are hidden, not closed, and come back with the connection.
	// A dialog with availableWhileSuspended stays usable
	property bool suspended: false
	// The page on display: the keyboard focus goes to it when a dialog is closed and its opener is gone
	property Item shownPage: null
	

	// Dialogs are hidden on a lost connection and closed on a logout by ApplicationMain: Events is not visible from this singleton.
	Component.onDestruction: {
		modalDialogModels.clear();
	}
	
	/*
		This signal is emitted when finished top level dialog.
		\c finished.
	*/
	signal finished(int result);
	
	/*
		Gives the keyboard focus to the page that has been put on display. The page behind it must not keep the focus:
		Delete pressed in a document would remove the row selected in the list.
	*/
	function focusPage(page){
		let isInDialog = false
		for (let item = page.parent; item; item = item.parent){
			if (item === container.activeView){
				isInDialog = true
				break
			}
		}

		if (!isInDialog){
			container.shownPage = page
		}

		// An open dialog keeps the focus and gives it to the page when it is closed
		if (isInDialog || container.count === 0){
			page.forceActiveFocus()
		}
	}

	/*
		Gives the keyboard focus back to the element that had it before a dialog.
	*/
	function restoreFocus(item){
		let target = item && item.visible ? item : container.shownPage
		if (target && target.visible){
			target.forceActiveFocus()
		}
	}

	function openDialog(comp, parameters, mode, callback, parentWindow){
		let dialogMode = mode !== undefined ? mode : Style.dialogMode !== undefined ? Style.dialogMode: "Internal";

		let dialogModel
		if(!parentWindow){
			dialogModel = modalDialogModels
		}
		else if(parentWindow.dialogManagerView){
			dialogModel = parentWindow.dialogManagerView.dialogsModel
		}
		else {
			dialogModel = modalDialogModels
		}

		/*for Windows style dialogs*/
		if(dialogMode == "External"){
			container.openWindow(comp, parameters);
		}
		else {
			if (callback){
				dialogCallback[comp] = callback;
			}
			
			dialogModel.append({"Component": comp, "Parameters": parameters});
		}
	}

	function openDialogInView(comp, parameters, parentWindow){
		parentWindow.dialogManagerView.dialogsModel.append({"Component": comp, "Parameters": parameters});
	}
	
	function closeDialog(index, parentWindow){
		let dialogModel
		if(!parentWindow){
			dialogModel = modalDialogModels
		}
		else if(parentWindow.dialogManagerView){
			dialogModel = parentWindow.dialogManagerView.dialogsModel
		}
		else {
			dialogModel = modalDialogModels
		}

		if (!index){
			index = -1;

			if (dialogModel.count > 0){
				index = dialogModel.count - 1;
			}
		}
		
		if (index >= 0 && index < dialogModel.count){
			let c = dialogModel.get(index).Component;
			itemUuidList.splice(index,1);
			delete dialogCallback[c];
			
			dialogModel.remove(index);
		}
	}
	
	function closeByComp(comp, parentWindow){
		let dialogModel
		if(!parentWindow){
			dialogModel = modalDialogModels
		}
		else if(parentWindow.dialogManagerView){
			dialogModel = parentWindow.dialogManagerView.dialogsModel
		}
		else {
			dialogModel = modalDialogModels
		}

		for (let i = 0; i < dialogModel.count; i++){
			let c = dialogModel.get(i).Component;
			if (c && c === comp){
				dialogModel.remove(i);
				itemUuidList.splice(i,1);
				delete dialogCallback[c];
				
				return true;
			}
		}
		
		return false;
	}
	function closeByUuid(uuid, parentWindow){
		let dialogModel
		if(!parentWindow){
			dialogModel = modalDialogModels
		}
		else if(parentWindow.dialogManagerView){
			dialogModel = parentWindow.dialogManagerView.dialogsModel
		}
		else {
			dialogModel = modalDialogModels
		}

		for (let i = 0; i < itemUuidList.length; i++){
			let uuidCurr = itemUuidList[i]
			if(uuidCurr == uuid){
				let c = dialogModel.get(i).Component;
				dialogModel.remove(i);
				delete dialogCallback[c];
				itemUuidList.splice(i,1);
				return true;
			}

		}

		return false;
	}
	
	// Closes the dialogs above the given one, the last opened first
	function closeAbove(uuid){
		let index = itemUuidList.indexOf(uuid)
		if (index < 0){
			return
		}

		while (modalDialogModels.count > index + 1){
			closeDialog()
		}
	}

	function dialogIsOpened(dialogComp, parentWindow){
		let dialogModel
		if(!parentWindow){
			dialogModel = modalDialogModels
		}
		else if(parentWindow.dialogManagerView){
			dialogModel = parentWindow.dialogManagerView.dialogsModel
		}
		else {
			dialogModel = modalDialogModels
		}

		for (let i = 0; i < dialogModel.count; i++){
			let c = dialogModel.get(i).Component;
			if (c && c === dialogComp){
				return true;
			}
		}
		
		return false;
	}
	
	function showInfoDialog(message){
		openDialog(infoDialog, {"message": message});
	}
	
	function showWarningDialog(message){
		openDialog(warningDialog, {"message": message});
	}
	
	function showCriticalDialog(message){
		openDialog(warningDialog, {"message": message});
	}
	
	function showErrorDialog(message){
		openDialog(warningDialog, {"message": message});
	}
	
	function closeAllDialogs(){
		while (modalDialogModels.count > 0){
			let c = modalDialogModels.get(0).Component;
			modalDialogModels.remove(0);
			delete dialogCallback[c];
		}
		itemUuidList = []
	}

	function onServerConnectionError(){
		closeAllDialogs()
	}

	/*!
		\qmlmethod void ModalDialogManager::showConfirmationDialog(string title, string message, var callback = undefined, bool choiceIsRequired = false)
		\brief Opens the confirmation dialog.

		This method displays a confirmation dialog with a title, message, and optional callback to handle the result.
		It is used to prompt the user for confirmation (e.g., Yes/No, OK/Cancel).

		\param title The title text shown at the top of the dialog.
		\param message The main message displayed in the body of the dialog.
		\param callback (optional) A function that will be called with the result of the user’s choice.
				It should accept one argument:
				- 'true' if the user confirmed the action (e.g., clicked "Yes" or "OK")
				- 'false' if the user canceled the action (e.g., clicked "No" or "Cancel")
				- 'undefined' if the dialog was closed in a way that doesn't produce a clear result (only if 'choiceIsRequired' is false)
		\param choiceIsRequired (optional) If true, the dialog cannot be closed without the user making a choice.
				Useful for preventing accidental dismissal (default is false).
	*/
	function showConfirmationDialog(title, message, callback, choiceIsRequired){
		if (!choiceIsRequired){
			choiceIsRequired = false
		}

		openDialog(confirmationDialogComp, {"message": message, "title": title, "choiceIsRequired": choiceIsRequired}, "Internal", callback);
	}
	
	property Component infoDialog: Component{
		ErrorDialog {
			title: qsTr("Information");
			onFinished: {}
		}
	}
	
	property Component warningDialog: Component{
		ErrorDialog {
			title: qsTr("Warning");
			onFinished: {}
		}
	}
	
	property Component criticalDialog: Component{
		CriticalErrorDialog {
			title: qsTr("Critical");
			onFinished: {}
		}
	}
	
	property Component confirmationDialogComp: Component{
		MessageDialog {
			property bool choiceIsRequired: false
			onStarted: {
				if (!choiceIsRequired){
					addCancelButton(qsTr("Cancel"))
				}
			}
		}
	}
	
	/*for Windows style dialogs*/
	function openWindow(comp, parameters){
		let obj = windowComp.createObject(container);
		obj.parameters = parameters;
		obj.sourceComponent = comp;
		for (let key in parameters){
			if(key == "modality"){
				obj[key] = parameters[key];
			}
		}
		obj.show();
	}
	
	property Component windowComp: Component {
		Window {
			id: windowObj;
			
			title: " ";
			
			flags: Qt.Dialog;
			modality: Qt.NonModal;//Qt.WindowModal
			
			width: Style.sizeHintBXS;
			height: width;
			
			property var parameters;
			property alias sourceComponent: windowLoader.sourceComponent;
			property Item item: !windowLoader.item ? null : windowLoader.item;
			
			function closeFunc(buttonId){
				windowObj.close();
			}
			
			Component.onDestruction:  {
			}
			
			onClosing:{
				windowObj.destroy();
			}
			
			onWidthChanged: {
				if(windowLoader.item){
					windowLoader.item.width = windowObj.width;
				}
			}
			
			onHeightChanged: {
				if(windowLoader.item){
					windowLoader.item.height = windowObj.height;
				}
			}
			
			Loader{
				id: windowLoader;
				
				onLoaded: {
					item.finished.connect(windowObj.closeFunc);
					windowObj.width = item.width;
					windowObj.height = item.height;
					
					for (let key in windowObj.parameters){
						if(item[key] !== undefined){
							item[key] = windowObj.parameters[key];
						}
					}
				}
			}
		}
	}
}
