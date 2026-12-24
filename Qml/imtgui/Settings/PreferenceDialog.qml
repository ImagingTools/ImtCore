import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtbaseSettingsSdl 1.0
import imtbaseImtBaseTypesSdl 1.0

Dialog {
	id: messageDialog
	
	title: qsTr("Preferences");

	width: Style.sizeHintXXXL;
	
	notClosingButtons: Enums.apply;
	
	// The address of the server is corrected here when there is no connection
	availableWhileSuspended: true
	
	property ParamsSet paramsSet: ParamsSet {}
	property SettingsController settingsController: SettingsController {}
	
	// State of the Apply waiting for the answers; shared with the callbacks, which are ignored after the dialog is closed
	property var applyState: null
	// The language was changed: the pages are read again in it when no Apply is waiting
	property bool pagesUpdateRequired: false
	
	Component.onCompleted: {
		updateButtons()
	}
	
	Component.onDestruction: {
		if (applyState){
			applyState.closed = true
		}
	}
	
	onLocalizationChanged: {
		updateButtons()
		
		messageDialog.pagesUpdateRequired = true
		if (messageDialog.applyState === null){
			messageDialog.updatePages()
		}
	}
	
	// The names and descriptions come from the server in the language of the user; the pages with unsaved changes keep them
	function updatePages(){
		messageDialog.pagesUpdateRequired = false
		
		let keptData = {}
		for (let key in messageDialog.paramIdsChanges){
			let parameter = messageDialog.settingsController.paramsSetController.getParameterById(key)
			if (parameter){
				keptData[key] = parameter.m_data
			}
		}
		
		Events.sendEvent("UpdatePreferencePage", keptData)
	}
	
	property int rootWidth: ModalDialogManager.activeView.width
	
	onRootWidthChanged: {
		let newWidth = Math.min(rootWidth - 2 * Style.marginM, 1000);
		
		if (messageDialog.width !== newWidth){
			messageDialog.width = newWidth;
		}
	}
	
	function updateButtons(){
		clearButtons()
		addButton(Enums.apply, qsTr("Apply"), false)
		addButton(Enums.cancel, qsTr("Close"), true)
	}
	
	onFinished: {
		if (buttonId == Enums.apply){
			messageDialog.apply()
		}
	}
	
	// Closed when every changed page is saved; the failed ones stay changed
	function apply(){
		let changes = messageDialog.paramIdsChanges
		let keys = Object.keys(changes)
		if (keys.length === 0){
			return
		}
		
		messageDialog.paramIdsChanges = {}
		messageDialog.setButtonEnabled(Enums.apply, false)
		
		let state = {"closed": false, "pendingCount": keys.length, "errors": [], "failedChanges": {}}
		messageDialog.applyState = state
		
		for (let i = 0; i < keys.length; i++){
			let key = keys[i]
			let callback = messageDialog.createSaveCallback(state, key, changes[key])
			if (!settingsController.saveParam(key, changes[key], callback)){
				callback(false, qsTr("Unable to save the settings"))
			}
		}
	}
	
	// An answer with an empty message is a cancel by the user: nothing is shown
	function createSaveCallback(state, key, changedIds){
		return function(ok, errorMessage){
			if (state.closed){
				return
			}
			
			if (!ok){
				state.failedChanges[key] = changedIds
				if (errorMessage !== ""){
					state.errors.push(errorMessage)
				}
			}
			
			state.pendingCount--
			if (state.pendingCount === 0){
				messageDialog.finishApply(state)
			}
		}
	}
	
	function finishApply(state){
		messageDialog.applyState = null
		
		// The changes made while waiting are kept with the failed ones
		for (let key in state.failedChanges){
			if (!(key in messageDialog.paramIdsChanges)){
				messageDialog.paramIdsChanges[key] = []
			}
			
			let changedIds = state.failedChanges[key]
			for (let i = 0; i < changedIds.length; i++){
				if (!messageDialog.paramIdsChanges[key].includes(changedIds[i])){
					messageDialog.paramIdsChanges[key].push(changedIds[i])
				}
			}
		}
		
		if (Object.keys(messageDialog.paramIdsChanges).length === 0){
			messageDialog.finished(Enums.close)
			return
		}
		
		messageDialog.setButtonEnabled(Enums.apply, true)
		
		if (messageDialog.pagesUpdateRequired){
			messageDialog.updatePages()
		}
		
		if (state.errors.length > 0){
			ModalDialogManager.showErrorDialog(state.errors.join("\n"))
		}
	}
	
	property var paramIdsChanges: ({})
	
	contentComp: Component {
		Preference {
			width: messageDialog.width;
			height: Style.sizeHintL
			paramsSet: messageDialog.paramsSet
			settingsController: messageDialog.settingsController
			
			onEditorModelDataChanged: {
				// Not applied again while the answers of the Apply are awaited
				messageDialog.buttons.setButtonState(Enums.apply, messageDialog.applyState === null);
				messageDialog.buttonsModel.setProperty(1, "name", qsTr("Cancel"));
				
				let changeObj = {}
				let mainParamId = paramId
				if (paramId.includes("/")){
					let ids = paramId.split("/")
					mainParamId = ids[0]
				}
				
				if (mainParamId in messageDialog.paramIdsChanges){
					if (!messageDialog.paramIdsChanges[mainParamId].includes(paramId)){
						messageDialog.paramIdsChanges[mainParamId].push(paramId)
					}
				}
				else{
					messageDialog.paramIdsChanges[mainParamId] = [paramId]
				}
			}
		}
	}
}
