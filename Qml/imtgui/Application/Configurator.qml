import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtbaseImtBaseTypesSdl 1.0

Rectangle {
	id: window;
	anchors.fill: parent;
	color: Style.backgroundColor2;
	property string localSettings;
	property bool modelIsDirty: false;

	/**
		Embedded mode: the configurator is a part of another application (e.g. the settings page of a service in
		Agentino, which runs this QML read from the configurator binary). It is set when the parent of the
		configurator has the property isConfiguratorHost == true: the parent exists already in Component.onCompleted,
		while a property set after the creation would come too late.
		Embedded, the configurator does not change the state of the application (style decorators, popup container,
		dialog view, loading events) and has no Close button. Apply, or the host calling applySettings() (e.g. with a
		Save command of its own, see applyButtonVisible and canSave), emits saveSettings(); the host saves the settings
		and calls settingsSaved() or settingsSaveFailed().
	*/
	property bool embedded: false;

	// The settings can be viewed only: Apply stays disabled
	property bool readOnly: false;

	/**
		Undo and redo of the changes of the settings: undo(), redo(), canUndo and canRedo. A step is the data of
		all pages, recorded once the edits have stopped; an undo creates again the editors of the changed pages only.
		The history starts with the settings set in localSettings and goes on over Apply; the settings are modified
		while they are not the ones saved last.
	*/
	readonly property bool canUndo: undoHistory.undoCount > 0 || undoHistory.pending
	readonly property bool canRedo: undoHistory.redoCount > 0 && !undoHistory.pending

	// Ctrl+Z, Ctrl+Shift+Z and Ctrl+Y while the configurator is shown. Embedded, the host turns them on: it may have
	// shortcuts of its own for the same keys, and two enabled ones are ambiguous (neither of them works).
	property bool undoShortcutsEnabled: !embedded;

	// Oldest steps are dropped past this
	property int maxUndoSteps: 50;

	// The settings can be saved now (applySettings): they are modified and not being saved
	readonly property bool canSave: window.modelIsDirty && !window.readOnly && !window.saving
	// Apply was pressed and the host has not reported yet (settingsSaved or settingsSaveFailed)
	property bool saving: false;

	// Embedded, the host may save with a command of its own (applySettings): the bar of the Apply button is hidden then
	property bool applyButtonVisible: true;

	signal saveSettings(string json);
	signal settingsSaved();
	signal settingsSaveFailed();

	property ParamsSet paramsSet: ParamsSet {}
	property alias settingsController: preferenceDialog.settingsController

	onLocalSettingsChanged: {
		undoHistory.clear()

		// The pages are created now: what the editors report meanwhile is not a change of the user
		undoHistory.startRestoring(true)

		paramsSet.createFromJson(localSettings)

		preferenceDialog.paramsSet = paramsSet;
	}

	function applySettings(){
		undoHistory.flush()
		undoHistory.applyingState = undoHistory.currentState

		// the C++ observer saves synchronously and may report back before any onSaveSettings handler runs
		window.saving = true
		loading.start()
		window.saveSettings(window.paramsSet.toJson());
	}

	function undo(){
		undoHistory.flush()

		if (undoHistory.undoStack.length === 0){
			return
		}

		let undoStack = undoHistory.undoStack.slice()
		let redoStack = undoHistory.redoStack.slice()

		redoStack.push(undoHistory.currentState)
		let state = undoStack.pop()

		undoHistory.setStacks(undoStack, redoStack)
		undoHistory.restore(state)
	}

	function redo(){
		undoHistory.flush()

		if (undoHistory.redoStack.length === 0){
			return
		}

		let undoStack = undoHistory.undoStack.slice()
		let redoStack = undoHistory.redoStack.slice()

		undoStack.push(undoHistory.currentState)
		let state = redoStack.pop()

		undoHistory.setStacks(undoStack, redoStack)
		undoHistory.restore(state)
	}

	onSettingsSaved: {
		// Settings set anew meanwhile (localSettings) are the saved ones
		if (!undoHistory.restoringLoaded){
			undoHistory.savedState = undoHistory.applyingState
		}
		window.saving = false
		undoHistory.updateModified()
		loading.stop()
		PopupManager.addSuccessMessage(qsTr("Settings have been saved successfully"), true)
	}

	onSettingsSaveFailed: {
		window.saving = false
		loading.stop()
		PopupManager.addErrorMessage(qsTr("Unable to save settings"), true)
	}
	
	Component.onCompleted: {
		if (window.parent && window.parent.isConfiguratorHost === true){
			window.embedded = true;
		}

		buttons.addButton({"id":Enums.apply, "name": qsTr("Apply"), "enabled": false});
		if (window.embedded){
			return;
		}

		buttons.addButton({"id":Enums.close, "name": qsTr("Close"), "enabled": true});

		Events.subscribeEvent("StartLoading", loading.start);
		Events.subscribeEvent("StopLoading", loading.stop);

		Style.setDecorators(decorators)

		PopupManager.popupContainer = popupContainer;

		dialogManagerLoader.active = true;
	}

	property Decorators decorators: decorators_

	Decorators {
		id: decorators_
	}

	Component.onDestruction: {
		if (window.embedded){
			return;
		}

		Events.unSubscribeEvent("StartLoading", loading.start);
		Events.unSubscribeEvent("StopLoading", loading.stop);
	}
	
	MouseArea{
		anchors.fill: parent;
		onClicked: {
			preferenceDialog.visible = true;
		}
	}
	
	Preference {
		id: preferenceDialog;

		anchors.top: parent.top;
		anchors.left: parent.left;
		anchors.right: parent.right;
		anchors.bottom: buttons.visible ? buttons.top : parent.bottom;

		settingsController: SettingsController {
			databaseAccessSettingsEditorComp: Component {
				DatabaseAccessSettingsEditor {
					id: databaseEditor

					// The backup runs the PostgreSQL tools on this machine: embedded, it is not the machine of
					// the database server
					backupComp: window.embedded ? null : databaseEditor.databaseBackupComp

					property Component databaseBackupComp: Component {
						DatabaseBackupController {
							databaseParams: databaseEditor.databaseParams
						}
					}
				}
			}
		}

		onEditorModelDataChanged: {
			if (undoHistory.restoring){
				return;
			}

			window.modelIsDirty = true;
			buttons.setButtonState(Enums.apply, !window.readOnly);

			undoHistory.pending = true;
			snapshotTimer.restart();
		}
	}

	// The history of the changes: a state is the list of the JSON data of the pages
	QtObject {
		id: undoHistory;

		property var undoStack: []
		property var redoStack: []
		// For the bindings: a changed element of an array does not notify
		property int undoCount: 0
		property int redoCount: 0

		property var currentState: []
		// The state saved last and the one being saved by Apply
		property var savedState: []
		property var applyingState: []

		// Edits not recorded as a step yet
		property bool pending: false
		// Pages are being created from data: the editors report changes that are not edits of the user
		property bool restoring: false
		// The end of the restoring takes the data as saved (the settings were loaded)
		property bool restoringLoaded: false

		function getState(){
			let state = []
			if (window.paramsSet && window.paramsSet.hasParameters()){
				for (let i = 0; i < window.paramsSet.m_parameters.count; i++){
					state.push(window.paramsSet.m_parameters.get(i).item.m_data)
				}
			}

			return state
		}

		function isSameState(state1, state2){
			if (state1.length !== state2.length){
				return false
			}

			for (let i = 0; i < state1.length; i++){
				if (state1[i] !== state2[i]){
					return false
				}
			}

			return true
		}

		function setStacks(newUndoStack, newRedoStack){
			while (window.maxUndoSteps > 0 && newUndoStack.length > window.maxUndoSteps){
				newUndoStack.shift()
			}

			undoStack = newUndoStack
			redoStack = newRedoStack
			undoCount = newUndoStack.length
			redoCount = newRedoStack.length
		}

		function clear(){
			snapshotTimer.stop()
			pending = false
			setStacks([], [])
			currentState = []
			savedState = []
			applyingState = []
		}

		// The edits since the last step become a step
		function flush(){
			snapshotTimer.stop()

			if (!pending){
				return
			}

			let state = getState()
			if (!isSameState(state, currentState)){
				let newUndoStack = undoStack.slice()
				newUndoStack.push(currentState)
				setStacks(newUndoStack, [])

				currentState = state
			}

			pending = false
			updateModified()
		}

		function restore(state){
			let pageCount = window.paramsSet && window.paramsSet.hasParameters() ? window.paramsSet.m_parameters.count : 0

			startRestoring(false)

			let changedPages = []
			for (let i = 0; i < pageCount && i < state.length; i++){
				if (window.paramsSet.m_parameters.get(i).item.m_data !== state[i]){
					preferenceDialog.setPageData(i, state[i])
					changedPages.push(i)
				}
			}

			// The change is shown: none of the changed pages is the current one
			if (changedPages.length > 0 && changedPages.indexOf(preferenceDialog.currentPageIndex) < 0){
				preferenceDialog.currentPageIndex = changedPages[0]
			}

			currentState = state
			updateModified()
		}

		function startRestoring(loaded){
			restoring = true
			restoringLoaded = restoringLoaded || loaded
			restoringTimer.restart()
		}

		function finishRestoring(){
			restoring = false

			// The editors may have written their data in their own way
			currentState = getState()
			if (restoringLoaded){
				savedState = currentState
				restoringLoaded = false
			}

			updateModified()
		}

		function updateModified(){
			window.modelIsDirty = !isSameState(currentState, savedState)
			buttons.setButtonState(Enums.apply, window.modelIsDirty && !window.readOnly)
		}
	}

	Timer {
		id: snapshotTimer;
		interval: 250;
		repeat: false;
		onTriggered: {
			undoHistory.flush()
		}
	}

	// The editors of the pages are created when the data is set; until then they do not report edits of the user
	Timer {
		id: restoringTimer;
		interval: 200;
		repeat: false;
		onTriggered: {
			undoHistory.finishRestoring()
		}
	}

	Shortcut {
		sequence: "Ctrl+Z";
		enabled: window.undoShortcutsEnabled && window.visible;
		onActivated: {
			window.undo()
		}
	}

	Shortcut {
		sequences: ["Ctrl+Shift+Z", "Ctrl+Y"];
		enabled: window.undoShortcutsEnabled && window.visible;
		onActivated: {
			window.redo()
		}
	}
	
	DialogButtons {
		id: buttons;

		// Not embedded, the bar has the Close button too
		visible: !window.embedded || window.applyButtonVisible;

		anchors.bottom: parent.bottom;
		anchors.right: parent.right;
		anchors.rightMargin: Style.marginM;
		anchors.bottomMargin: Style.marginM;

		// The buttons are added in Component.onCompleted of the configurator: embedded, it has no Close button
		onButtonClicked: {
			if (buttonId == Enums.apply){
				window.applySettings();
			}
			else if (buttonId == Enums.close){
				if (window.modelIsDirty){
					ModalDialogManager.openDialog(saveDialog, {"message": qsTr("Save all changes ?")});
				}
				else{
					Qt.quit();
				}
			}
		}
	}
	
	Component {
		id: saveDialog;
		
		MessageDialog {
			Component.onCompleted: {
				addButton(Enums.cancel, qsTr("Cancel"), true)
			}
			
			onFinished: {
				if (buttonId == Enums.yes){
					window.saveSettings(window.paramsSet.toJson());
					Qt.quit();
				}
				else if (buttonId == Enums.no){
					Qt.quit();
				}
			}
		}
	}
	
	// The view of the modal dialogs of the application (ModalDialogManager.activeView): an embedded configurator
	// leaves it to its host
	Loader {
		id: dialogManagerLoader;
		anchors.fill: parent;
		z: 30;
		active: false;

		sourceComponent: Component {
			DialogManagerView {}
		}
	}
	
	Loading {
		id: loading;
		anchors.fill: parent;
		visible: false;
	}
	
	PopupContainer {
		id: popupContainer;
		z: 10000
		anchors.right: parent.right;
		anchors.rightMargin: Style.marginM;
		anchors.bottom: buttons.top;
		anchors.bottomMargin: Style.marginM;
	}
}


