import QtQuick 2.12
import imtcontrols 1.0
import imtbaseCollectionDocumentServiceSdl 1.0

QtObject {
	id: root

	property string documentId
	property string documentName
	property string documentTypeId
	property var documentManager: null

	property var registeredViews: []
	property var registeredRepresentation: []

	signal viewRegistered(var view, var representationController, bool updateRepresentation)
	signal viewUnregistered(var view)
	signal viewVisibilityChanged(var view, bool visible)

	Component.onDestruction: {
		while (registeredViews.length > 0){
			unregisterView(registeredViews[registeredViews.length - 1])
		}
	}

	onViewRegistered: {
		if (view){
			if (view.objectName === "DocumentViewBase"){
				if (view.documentManager !== undefined){
					view.documentId = documentId
					view.documentTypeId = documentTypeId
					view.documentManager = documentManager
				}
			}

			view.setBlockingUpdateModel(true)
			view.model = representationController.representationModel
			view.commandActivated.connect(onCommandActivated)
			view.modelDataChanged.connect(onModelDataChanged)
			view.guiUpdated.connect(onGuiUpdated)
			view.guiVisibleChanged.connect(onGuiVisibleChanged)

			representationController.representationUpdated.connect(onRepresentationUpdated)
			representationController.startUpdateRepresentation.connect(onStartUpdateRepresentation)

			// Document updates are tracked by view so closing one cannot release another view's save.
			let registeredView = view
			let connection = {
				"pendingUpdates": 0,
				"isRead": false,
				"reload": function(){
					root.updateRepresentation(root.registeredViews.indexOf(registeredView))
				},
				"updateError": "",
				"updateStarted": function(updatedDocumentId){
					if (updatedDocumentId === root.documentId && representationController.waitForUpdatesBeforeSave){
						if (connection.pendingUpdates === 0)
							connection.updateError = ""
						connection.pendingUpdates++
					}
				},
				"updateFinished": function(updatedDocumentId){
					root.finishUpdate(connection, updatedDocumentId, "")
				},
				"updateFailed": function(updatedDocumentId, message){
					root.finishUpdate(connection, updatedDocumentId, message || qsTr("The changes could not be saved"))
					root.onUpdateDocumentFailed(updatedDocumentId, message)
				},
				"representationFailed": function(failedDocumentId, message){
					root.onUpdateRepresentationFailed(registeredView, failedDocumentId, message)
				},
				"viewDestroyed": function(){
					root.unregisterView(registeredView)
				}
			}
			representationController.updateRepresentationFailed.connect(connection.representationFailed)
			if (view.reloadRequested){
				view.reloadRequested.connect(connection.reload)
			}
			representationController.startUpdateDocument.connect(connection.updateStarted)
			representationController.documentUpdated.connect(connection.updateFinished)
			representationController.updateDocumentFailed.connect(connection.updateFailed)
			view.Component.destruction.connect(connection.viewDestroyed)
			_internal.viewConnections.push(connection)

			if (documentManager && view.commandsController){
				let isDirty = documentManager.documentIsDirty(documentId)
				view.commandsController.setCommandIsEnabled("Save", isDirty && !isReadOnly())
				if (isReadOnly()){
					view.commandsController.setCommandIsEnabled("Undo", false)
					view.commandsController.setCommandIsEnabled("Redo", false)
				}
			}

			if (updateRepresentation){
				if (view.visible){
					representationController.updateRepresentationFromDocument()
				}
				else{
					if (!_internal.requestUpdateViews.includes(view)){
						_internal.requestUpdateViews.push(view)
					}
				}
			}

			if (view.objectName === "DocumentViewBase"){
				if (view.representationController !== undefined){
					view.representationController = representationController
				}
			}
		}
	}

	function onCommandActivated(commandId){
		if (commandId === "Undo"){
			onUndo()
		}
		else if (commandId === "Redo"){
			onRedo()
		}
		else if (commandId === "Save"){
			onSave()
		}
	}

	property Connections documentManagerConnections: Connections {
		target: root.documentManager

		function onStartSaveDocument(documentId){
			if (documentId !== root.documentId){
				return
			}
			root._internal.saveRequested = false
		}

		function onUndoInfoReceived(documentId, availableUndoSteps, availableRedoSteps, isDirty){
			if (documentId !== root.documentId){
				return
			}

			let isReadOnly = root.isReadOnly()
			for (let i = 0; i < root.registeredViews.length; ++i){
				if (root.registeredViews[i].commandsController){
					root.registeredViews[i].commandsController.setCommandIsEnabled("Undo", availableUndoSteps > 0 && !isReadOnly)
					root.registeredViews[i].commandsController.setCommandIsEnabled("Redo", availableRedoSteps > 0 && !isReadOnly)
					root.registeredViews[i].commandsController.setCommandIsEnabled("Save", isDirty && !isReadOnly)
				}
			}
		}

		function onDocumentIsDirtyChanged(documentId, isDirty){
			if (documentId !== root.documentId){
				return
			}

			let isReadOnly = root.isReadOnly()
			for (let i = 0; i < root.registeredViews.length; ++i){
				if (root.registeredViews[i].commandsController){
					root.registeredViews[i].commandsController.setCommandIsEnabled("Save", isDirty && !isReadOnly)
				}
			}
		}

		function onDocumentIsReadOnlyChanged(documentId){
			if (documentId !== root.documentId || !root.isReadOnly()){
				return
			}

			for (let i = 0; i < root.registeredViews.length; ++i){
				if (root.registeredViews[i].commandsController){
					root.registeredViews[i].commandsController.setCommandIsEnabled("Undo", false)
					root.registeredViews[i].commandsController.setCommandIsEnabled("Redo", false)
					root.registeredViews[i].commandsController.setCommandIsEnabled("Save", false)
				}
			}
		}

		function onDocumentManagerChanged(typeOperation, objectId, documentId, documentName, sourceId, changeIds){
			if (documentId !== root.documentId){
				return
			}

			// A document being closed is not read again
			if (typeOperation === EDocumentOperationEnum.s_documentChanged && !root.documentManager.documentIsClosing(documentId)){
				root.onDocumentChanged(sourceId, changeIds)
			}

			if (typeOperation === EDocumentOperationEnum.s_documentSaved){
				for (let i = 0; i < root.registeredViews.length; ++i){
					if (root.registeredViews[i] && typeof root.registeredViews[i].documentSaved === "function"){
						root.registeredViews[i].documentSaved()
					}
				}
			}
		}

		function onDocumentNameChanged(documentId, oldName, newName){
			if (documentId !== root.documentId){
				return
			}

			root.documentName = newName

			if (root._internal.saveRequested){
				root._internal.saveRequested = false
				root.onSave()
			}
		}
	}

	function onStartUpdateRepresentation(documentId, representation){
		if (root.documentId !== documentId){
			return
		}

		for (let i = 0; i < registeredViews.length; ++i){
			if (registeredViews[i].model === representation){
				registeredViews[i].setBlockingUpdateModel(true)
				_internal.updateCounters[i] = _internal.updateCounters[i] + 1
				_internal.failedViews[i] = false
				if (registeredViews[i].loadError){
					registeredViews[i].showSkeleton()
				}
				break
			}
		}

		documentManager.startUpdateRepresentation(documentId, representation)
	}

	function onRepresentationUpdated(documentId, representation){
		if (root.documentId !== documentId){
			return
		}

		for (let i = 0; i < registeredViews.length; ++i){
			if (registeredViews[i].model === representation){
				_internal.viewConnections[i].isRead = true
				_internal.updateCounters[i] = _internal.updateCounters[i] - 1
				if (_internal.updateCounters[i] <= 0){
					_internal.updateCounters[i] = 0
					registeredViews[i].setBlockingUpdateModel(false)
				}

				registeredViews[i].doUpdateGui()
				break
			}
		}

		documentManager.documentRepresentationUpdated(documentId, representation)
	}

	// True if a view says itself why its content could not be read: no message beside it
	function isLoadErrorShown(){
		return registeredViews.some(function(view){ return view && view.loadError !== undefined && view.loadError !== "" })
	}

	function onUpdateRepresentationFailed(view, documentId, message){
		if (root.documentId !== documentId){
			return
		}

		let index = registeredViews.indexOf(view)
		if (index >= 0){
			_internal.updateCounters[index] = 0
			_internal.failedViews[index] = true

			// Nothing was read yet: the empty view must not be taken for the document or be sent to the server
			if (!_internal.viewConnections[index].isRead && message !== "" && typeof view.showLoadError === "function"){
				view.showLoadError(message)
				documentManager.updateRepresentationFailed(documentId, message)
				return
			}

			view.setBlockingUpdateModel(false)
			if (typeof view.showContent === "function"){
				view.showContent()
			}
		}

		documentManager.updateRepresentationFailed(documentId, message)
	}

	function onUpdateDocumentFailed(documentId, message){
		if (root.documentId !== documentId){
			return
		}

		documentManager.updateDocumentFailed(documentId, message)
	}

	// A visible view refuses the save while its input is not acceptable (acceptsSave() is optional).
	function viewsAcceptSave(){
		for (let i = 0; i < registeredViews.length; ++i){
			let view = registeredViews[i]
			if (view.visible && typeof view.acceptsSave === "function" && !view.acceptsSave()){
				return false
			}
		}

		return true
	}

	// SaveDocument can use the updated representation only after the server has applied it.
	function saveAfterUpdates(sendSave){
		if (_internal.pendingSave)
			return

		_internal.pendingSave = sendSave
		flushPendingSave()
		if (_internal.pendingSave)
			saveTimeout.restart()
	}

	// Undo and Redo take the text still being typed into account: the document gets it first.
	function sendAfterUpdates(sendCommand){
		if (_internal.pendingHistoryCommand)
			return

		Events.sendEvent("CommitInput")
		if (hasPendingDocumentUpdates())
			_internal.pendingHistoryCommand = sendCommand
		else
			sendCommand()
	}

	function flushPendingHistoryCommand(error){
		// A failure cancels the queued command even if other updates are still in flight.
		if (!_internal.pendingHistoryCommand || (error === "" && hasPendingDocumentUpdates()))
			return

		let sendCommand = _internal.pendingHistoryCommand
		_internal.pendingHistoryCommand = null
		if (error === "")
			sendCommand()
	}

	function hasPendingDocumentUpdates(){
		for (let connection of _internal.viewConnections){
			if (connection.pendingUpdates > 0)
				return true
		}
		return false
	}

	function finishUpdate(connection, updatedDocumentId, error){
		if (updatedDocumentId !== documentId || connection.pendingUpdates === 0)
			return

		connection.pendingUpdates--
		if (error !== "")
			connection.updateError = error
		flushPendingHistoryCommand(error)
		flushPendingSave()
	}

	function flushPendingSave(){
		if (!_internal.pendingSave)
			return

		let waiting = false
		for (let connection of _internal.viewConnections){
			if (connection.updateError !== ""){
				cancelPendingSave(connection.updateError)
				return
			}
			waiting = waiting || connection.pendingUpdates > 0
		}
		if (waiting)
			return

		let sendSave = _internal.pendingSave
		_internal.pendingSave = null
		saveTimeout.stop()
		sendSave()
	}

	function cancelPendingSave(message){
		_internal.pendingSave = null
		saveTimeout.stop()
		if (documentManager)
			documentManager.saveDocumentFailed(documentId, message)
	}

	property Timer saveTimeout: Timer {
		interval: 30000
		onTriggered: root.cancelPendingSave(qsTr("The server did not confirm the changes. The document was not saved."))
	}

	// Writes the GUI state of the visible views to the document.
	function commitChanges(){
		for (let i = 0; i < registeredViews.length; ++i){
			if (registeredViews[i].visible){
				registeredViews[i].doUpdateModel()
			}
		}
	}

	function onGuiUpdated(view, model){
		if (registeredViews.includes(view)){
			documentManager.documentGuiUpdated(documentId, model)
		}
	}

	function onGuiVisibleChanged(view, visible){
		if (registeredViews.includes(view)){
			if (visible && _internal.requestUpdateViews.includes(view)){
				let index = registeredViews.indexOf(view)

				registeredRepresentation[index].updateRepresentationFromDocument()
				
				let viewIndex = _internal.requestUpdateViews.indexOf(view)
				if (viewIndex >= 0){
					_internal.requestUpdateViews.splice(viewIndex, 1)
				}
			}

			viewVisibilityChanged(view, visible)
		}
	}

	function onModelDataChanged(view, model){
		if (registeredViews.includes(view)){
			let index = registeredViews.indexOf(view)
			if (_internal.updateCounters[index] > 0){
				// Change originates from representation load (updateRepresentationFromDocument),
				// must not trigger reverse updateDocumentFromRepresentation.
				return
			}
			sendUpdate(index)
		}
	}

	// Writes the representation of the view to the document; the source ID of the update tells its change notification
	function sendUpdate(viewIndex){
		let sourceId = registeredRepresentation[viewIndex].updateDocumentFromRepresentation()
		if (!sourceId){
			return
		}

		let sourceIds = _internal.ownSourceIds[viewIndex]
		sourceIds.push(sourceId)
		if (sourceIds.length > _internal.maxOwnSourceIds){
			sourceIds.shift()
		}
		_internal.ownSourceIds[viewIndex] = sourceIds
	}

	// Index of the view whose update made the change, -1 for a change of another session, an undo or the server
	function findSourceViewIndex(sourceId){
		if (!sourceId){
			return -1
		}

		for (let i = 0; i < _internal.ownSourceIds.length; ++i){
			if (_internal.ownSourceIds[i].indexOf(sourceId) >= 0){
				return i
			}
		}

		return -1
	}

	// Each controller decides whether its representation is read again; a view whose last read failed is read anyway.
	function onDocumentChanged(sourceId, changeIds){
		let ids = changeIds ? changeIds : []
		let sourceViewIndex = findSourceViewIndex(sourceId)

		for (let i = 0; i < registeredViews.length; ++i){
			let changeSource = DocumentRepresentationController.ChangeSource.External
			if (i === sourceViewIndex){
				changeSource = DocumentRepresentationController.ChangeSource.Own
			}
			else if (sourceViewIndex >= 0){
				changeSource = DocumentRepresentationController.ChangeSource.DocumentView
			}

			if (_internal.failedViews[i] || registeredRepresentation[i].isUpdateRequired(ids, changeSource)){
				updateRepresentation(i)
			}
		}
	}

	function registerView(view, representationController, updateRepr){
		if (!view){
			console.error("Unable to register invalid view")
			return
		}

		if (!representationController){
			console.error("Unable to register view with invalid representation controller")
			return
		}

		registeredViews.push(view)
		registeredRepresentation.push(representationController)
		_internal.updateCounters.push(0)
		_internal.failedViews.push(false)
		_internal.ownSourceIds.push([])
		
		viewRegistered(view, representationController, updateRepr)
	}

	function unregisterView(view){
		let index = registeredViews.indexOf(view)
		if (index < 0){
			return
		}

		let representationController = registeredRepresentation[index]
		let connection = _internal.viewConnections[index]

		view.commandActivated.disconnect(onCommandActivated)
		view.modelDataChanged.disconnect(onModelDataChanged)
		view.guiUpdated.disconnect(onGuiUpdated)
		view.guiVisibleChanged.disconnect(onGuiVisibleChanged)
		view.Component.destruction.disconnect(connection.viewDestroyed)
		if (view.reloadRequested){
			view.reloadRequested.disconnect(connection.reload)
		}

		representationController.representationUpdated.disconnect(onRepresentationUpdated)
		representationController.startUpdateRepresentation.disconnect(onStartUpdateRepresentation)
		representationController.updateRepresentationFailed.disconnect(connection.representationFailed)
		representationController.startUpdateDocument.disconnect(connection.updateStarted)
		representationController.documentUpdated.disconnect(connection.updateFinished)
		representationController.updateDocumentFailed.disconnect(connection.updateFailed)

		if (connection.pendingUpdates > 0 && _internal.pendingSave)
			cancelPendingSave(qsTr("The editor was closed before its changes were saved"))

		registeredViews.splice(index, 1)
		registeredRepresentation.splice(index, 1)
		_internal.updateCounters.splice(index, 1)
		_internal.failedViews.splice(index, 1)
		_internal.ownSourceIds.splice(index, 1)
		_internal.viewConnections.splice(index, 1)
		flushPendingHistoryCommand("")

		let requestIndex = _internal.requestUpdateViews.indexOf(view)
		if (requestIndex >= 0){
			_internal.requestUpdateViews.splice(requestIndex, 1)
		}

		viewUnregistered(view)
	}

	function isReadOnly(){
		if (!documentManager || typeof documentManager.documentIsReadOnly !== "function"){
			return false
		}

		return documentManager.documentIsReadOnly(documentId)
	}

	function onUndo(){
		if (!documentManager){
			console.error("Unable to handle Undo command. Error: Document manager is invalid")
			return
		}

		if (isReadOnly()){
			return
		}

		sendAfterUpdates(function(){
			documentManager.doUndo(documentId, 1)
		})
	}

	function onRedo(){
		if (!documentManager){
			console.error("Unable to handle Redo command. Error: Document manager is invalid")
			return
		}

		if (isReadOnly()){
			return
		}

		sendAfterUpdates(function(){
			documentManager.doRedo(documentId, 1)
		})
	}

	function onSave(){
		if (!documentManager){
			console.error("Unable to handle Save command. Error: Document manager is invalid")
			return
		}

		if (isReadOnly()){
			return
		}

		if (!viewsAcceptSave()){
			return
		}

		commitChanges()
		doSave()
	}

	function doSave(){
		if (documentManager.hasDocumentNameProvider(documentTypeId)){
			documentManager.saveDocument(documentId, "")
		}
		else if (documentName.length === 0){
			_internal.saveRequested = true
			documentManager.requestDocumentName(documentId, documentTypeId)
		}
		else{
			documentManager.saveDocument(documentId, documentName)
		}
	}

	function updateRepresentationForAllViews(){
		for (let i = 0; i < registeredViews.length; ++i){
			updateRepresentation(i)
		}
	}

	// Hidden views are updated when they become visible.
	function updateRepresentation(viewIndex){
		let view = registeredViews[viewIndex]
		if (view.visible){
			registeredRepresentation[viewIndex].updateRepresentationFromDocument()
		}
		else if (!_internal.requestUpdateViews.includes(view)){
			_internal.requestUpdateViews.push(view)
		}
	}

	function releaseView(viewIndex){
		if (_internal.updateCounters[viewIndex] <= 0){
			registeredViews[viewIndex].setBlockingUpdateModel(false)
		}
		registeredViews[viewIndex].doUpdateGui()
	}

	function representationRequired(viewIndex, isNewDocument){
		return !isNewDocument || registeredRepresentation[viewIndex].requestRepresentationOnCreate
	}

	// Hidden views count only while no view is visible: their representation is requested once shown.
	function isAwaitingRepresentation(isNewDocument){
		let hasVisibleView = false
		for (let i = 0; i < registeredViews.length; ++i){
			if (registeredViews[i].visible){
				hasVisibleView = true
				if (representationRequired(i, isNewDocument)){
					return true
				}
			}
		}

		if (hasVisibleView){
			return false
		}

		for (let i = 0; i < registeredViews.length; ++i){
			if (representationRequired(i, isNewDocument)){
				return true
			}
		}

		return false
	}

	function isUpdatingRepresentation(){
		for (let i = 0; i < _internal.updateCounters.length; ++i){
			if (_internal.updateCounters[i] > 0){
				return true
			}
		}

		return false
	}

	// Cleared for a view when its representation is requested again.
	function hasFailedRepresentation(){
		return _internal.failedViews.includes(true)
	}

	function updateDocumentForAllViews(){
		for (let i = 0; i < registeredViews.length; ++i){
			registeredViews[i].setBlockingUpdateModel(true)
			sendUpdate(i)
		}
	}

	property QtObject _internal: QtObject {
		property var requestUpdateViews: []
		property bool saveRequested: false
		property var pendingSave: null
		property var pendingHistoryCommand: null
		property var updateCounters: []
		property var failedViews: []
		property var viewConnections: []
		// Source IDs of the last updates of each view; the oldest are dropped
		property var ownSourceIds: []
		property int maxOwnSourceIds: 16
	}
}
