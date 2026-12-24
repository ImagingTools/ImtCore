import QtQuick 2.12
import Acf 1.0
import imtgui 1.0
import imtcontrols 1.0

QtObject {
	id: documentManager

	property string defaultDocumentName: qsTr("<no name>")
	property int documentsCount: documentsModel.count
	property Item activeView // Document Manager view
	property string typeId // Document Manager type-ID

	property ListModel documentsModel: ListModel {
		dynamicRoles: true
	}

	/*!
		This signal is committed when the user closes the document. The corresponding handler is
		\c onDocumentClosed.
	*/
	signal documentClosed(string documentId)

	/*!
		This signal is detected when the user opens or creates a new document. The corresponding handler is
		\c onDocumentAdded.
	*/
	signal documentAdded(string documentId)

	/*!
		This signal is detected when the user saves the document. The corresponding handler is
		\c onDocumentSaved.
	*/
	signal documentSaved(string documentId)
	signal documentSavingStarted(string documentId)
	signal documentSavingFailed(string documentId, string message)
	
	/*!
		This signal is detected when the document becomes modified. The corresponding handler is
		\c onDocumentIsDirtyChanged.
	*/
	signal documentIsDirtyChanged(string documentId, bool isDirty)
	
	signal documentOpeningStarted(string documentId)
	signal documentOpened(string documentId)
	signal documentOpeningFailed(string documentId, string message)
	
	// A document that could not be saved stays open, also after its next save
	onDocumentSavingFailed: {
		let index = internal.m_closingDocuments.indexOf(documentId)
		if (index !== -1){
			internal.m_closingDocuments.splice(index, 1)
		}
	}

	// callback(undefined) - cancel, callback(false) - close, callback(true) - save and close
	signal tryCloseDirtyDocument(string documentId, var callback)

	signal documentTypeIdRegistered(string documentTypeId)

	// ObjectId -> true for documents another organization shared for viewing only
	property var readOnlyObjectIds: ({})
	property var systemObjectIds: ({})
	property var ownViewStates: ({}) // DocumentId -> state of the view before its document became read-only

	property Component readOnlyAlertComp: Component {
		Rectangle {
			color: Style.popupWarningBackgroundColor

			BaseText {
				anchors.verticalCenter: parent.verticalCenter
				anchors.left: parent.left
				anchors.leftMargin: Style.marginL
				anchors.right: parent.right
				anchors.rightMargin: Style.marginL

				text: qsTr("This document was shared with your organization for viewing only. Changes cannot be saved.")
				elide: Text.ElideRight
			}
		}
	}

	property Component systemAlertComp: Component {
		Rectangle {
			color: Style.popupWarningBackgroundColor

			BaseText {
				anchors.verticalCenter: parent.verticalCenter
				anchors.left: parent.left
				anchors.leftMargin: Style.marginL
				anchors.right: parent.right
				anchors.rightMargin: Style.marginL

				text: qsTr("This is a system document. Only the superuser can change it.")
				elide: Text.ElideRight
			}
		}
	}

	// A system document opened read-only gets its own alert: it was not shared, only the superuser changes it
	function setObjectReadOnly(objectId, readOnly, isSystem){
		if (!objectId){
			return
		}

		let wasReadOnly = isObjectReadOnly(objectId)
		let wasSystem = isObjectSystem(objectId)

		if (readOnly){
			documentManager.readOnlyObjectIds[objectId] = true
		}
		else{
			delete documentManager.readOnlyObjectIds[objectId]
		}

		if (readOnly && isSystem === true){
			documentManager.systemObjectIds[objectId] = true
		}
		else{
			delete documentManager.systemObjectIds[objectId]
		}

		if (wasReadOnly !== isObjectReadOnly(objectId) || wasSystem !== isObjectSystem(objectId)){
			applyObjectAccess(objectId)
		}
	}

	function applyObjectAccess(documentId){
		let documentData = getDocumentDataById(documentId)
		if (!documentData || !documentData.view){
			return
		}

		let view = documentData.view
		let ownState = documentManager.ownViewStates[documentId]
		if (documentManager.isObjectReadOnly(documentId)){
			if (!ownState){
				documentManager.ownViewStates[documentId] = {"readOnly": view.readOnly === true, "commandsPanelVisible": view.commandsPanelVisible}
			}
			view.readOnly = true
			if (view.commandsPanelVisible !== undefined){
				view.commandsPanelVisible = false
			}
			if (typeof view.setAlertPanel === "function"){
				view.setAlertPanel(documentManager.isObjectSystem(documentId) ? documentManager.systemAlertComp : documentManager.readOnlyAlertComp)
			}
		}
		else if (ownState){
			delete documentManager.ownViewStates[documentId]
			view.readOnly = ownState.readOnly
			if (ownState.commandsPanelVisible !== undefined){
				view.commandsPanelVisible = ownState.commandsPanelVisible
			}
			if (typeof view.setAlertPanel === "function"){
				view.setAlertPanel(undefined)
			}
		}
	}

	function isObjectSystem(objectId){
		return objectId !== "" && documentManager.systemObjectIds[objectId] === true
	}

	function isObjectReadOnly(objectId){
		return objectId !== "" && documentManager.readOnlyObjectIds[objectId] === true
	}
	
	function getActiveView()
	{
		return activeView;
	}

	function getTypeId()
	{
		return typeId
	}

	function getDocumentTypeId(documentId)
	{
		let index = getDocumentIndexByDocumentId(documentId);
		if (index >= 0){
			return documentsModel.get(index).typeId;
		}

		return String();
	}

	function getSupportedDocumentTypeIds(){
		return Object.keys(internal.m_registeredView)
	}

	function getDocumentName(documentId){
		let index = getDocumentIndexByDocumentId(documentId);
		if (index >= 0){
			return documentsModel.get(index).name;
		}

		return ""
	}

	function registerDocumentValidator(documentTypeId, validatorComp){
		if (!documentIsRegistered(documentTypeId)){
			console.error("Unable to register validator. Document with documentTypeId: ", documentTypeId, " unregistered!");

			return false;
		}

		internal.m_registeredValidators[documentTypeId] = validatorComp;

		return true;
	}


	function registerDocumentDataController(documentTypeId, dataControllerComp){
		internal.m_registeredDataControllers[documentTypeId] = dataControllerComp;

		return true;
	}

	function unRegisterDocumentDataController(documentTypeId){
		delete internal.m_registeredDataControllers[documentTypeId]

		return true;
	}


	function registerDocumentView(documentTypeId, viewComp)
	{
		if (documentTypeId === "" || !viewComp){
			return false;
		}

		internal.m_registeredView[documentTypeId] = viewComp

		documentTypeIdRegistered(documentTypeId)

		return true
	}

	function unRegisterDocumentTypeId(documentTypeId)
	{
		if (!documentIsRegistered(documentTypeId)){
			return false;
		}

		delete internal.m_registeredView.documentTypeId

		return true
	}


	function getDocumentViewComp(documentTypeId)
	{
		if (!documentIsRegistered(documentTypeId)){
			return null;
		}

		return internal.m_registeredView[documentTypeId]
	}


	function getDocumentViewCompByDocumentId(documentId)
	{
		let documentData = getDocumentDataById(documentId);

		return documentData ? documentData.viewComp : undefined;
	}


	function getDocumentValidator(documentTypeId){
		if (documentTypeId in internal.m_registeredValidators){
			let validatorComp = internal.m_registeredValidators[documentTypeId];

			return validatorComp.createObject(documentManager);
		}

		return null;
	}


	function documentIsRegistered(documentTypeId)
	{
		return documentTypeId in internal.m_registeredView;
	}


	function dataControllerIsRegistered(documentTypeId)
	{
		return documentTypeId in internal.m_registeredDataControllers;
	}


	function getDocumentDataController(documentTypeId)
	{
		if (!dataControllerIsRegistered(documentTypeId)){
			console.warn("Data controller for documents with type-ID: ", documentTypeId, " is unregistered!");

			return defaultDataController.createObject(documentManager);
		}

		let dataControllerComp = internal.m_registeredDataControllers[documentTypeId];
		return dataControllerComp.createObject(documentManager);
	}


	function insertNewDocument(documentTypeId, name)
	{
		let documentId = UuidGenerator.generateUUID()
		let documentData = createTemplateDocument(documentId, documentTypeId);
		if (!documentData){
			return false;
		}

		addDocumentToModel(documentId, name, documentTypeId, documentData);

		if (documentData.documentDataController){
			documentData.documentDataController.createDocumentModel();
		}

		return true;
	}

	function getDocumentData(index){
		if (index < 0 || index >= documentsModel.count){
			return null;
		}

		return documentsModel.get(index).documentData;
	}

	function getDocumentDataById(documentId){
		let index = getDocumentIndexByDocumentId(documentId);
		if (index >= 0){
			return documentsModel.get(index).documentData;
		}

		return null;
	}

	function createTemplateDocument(documentId, documentTypeId){
		let singleDocumentData = singleDocumentDataComp.createObject(documentManager);
		if (singleDocumentData){
			singleDocumentData.documentId = documentId;
			singleDocumentData.documentTypeId = documentTypeId;

			let viewComp = getDocumentViewComp(documentTypeId);
			if (!viewComp){
				console.error("Unable to create view for document with type-ID '"+documentTypeId+"'")
				return null
			}

			singleDocumentData.viewComp = viewComp;

			let documentDataController = getDocumentDataController(documentTypeId);
			if (documentDataController){
				documentDataController.documentId = singleDocumentData.documentId;
				singleDocumentData.documentDataController = documentDataController;
			}

			let documentValidator = getDocumentValidator(documentTypeId);
			if (documentValidator){
				singleDocumentData.documentValidator = documentValidator;
			}

			return singleDocumentData;
		}

		return null;
	}

	function openDocument(documentId, documentTypeId, name)
	{
		console.debug("DocumentService.qml openDocument", documentId, documentTypeId, name)
		let index = getDocumentIndexByDocumentId(documentId);
		if (index >= 0){
			// already opened
			documentAdded(documentId);

			return;
		}

		documentOpeningStarted(documentId, documentTypeId)

		let documentData = createTemplateDocument(documentId, documentTypeId);
		if (!documentData){
			return false;
		}

		documentData.isNew = false;

		let onResult = function(){
			// Prefer the name passed by the opener (Topology / collection row). If it was
			// empty, use the loaded document model name so tabs do not stay "<no name>".
			let resolvedName = name
			if ((resolvedName === undefined || resolvedName === null || resolvedName === "")
					&& documentData.documentDataController
					&& documentData.documentDataController.documentName){
				resolvedName = documentData.documentDataController.documentName
			}
			addDocumentToModel(documentId, resolvedName, documentTypeId, documentData);

			documentData.documentDataController.modelChanged.disconnect(onResult);
		}

		if (documentData.documentDataController){
			documentData.documentDataController.modelChanged.connect(onResult);
			documentData.documentDataController.updateDocumentModel();
		}
		else{
			documentOpeningFailed(documentId, qsTr("Unable to get a model for document. Error: Document data controller is invalid"))
		}

		return true;
	}

	function addDocumentToModel(documentId, name, documentTypeId, documentData)
	{
		documentsModel.append({
								"id": documentId,
								"name": name !== undefined ? name : "",
								"typeId": documentTypeId,
								"documentData": documentData,
								"isNew": documentData.isNew
							});

		documentAdded(documentId);
	}

	/*!
		Save document by ID.
		\param      documentId           UUID of the document
	*/
	function saveDocument(documentId)
	{
		let index = getDocumentIndexByDocumentId(documentId);
		if (index >= 0){
			let isNew = documentsModel.get(index).isNew;
			let document = documentsModel.get(index).documentData;
			if (document.isDirty){
				documentSavingStarted(documentId)

				if (document.view){
					if (!document.view.readOnly){
						document.view.doUpdateModel();
					}
				}

				let data = {}
				let documentIsValid = documentManager.documentIsValid(document, data);
				if (!documentIsValid){
					documentSavingFailed(documentId, data.message)

					return;
				}

				if (document.documentDataController){
					document.isSaving = true;
					if (isNew){
						document.documentDataController.insertDocument();
					}
					else{
						document.documentDataController.saveDocument();
					}
				}
			}
		}
	}


	function onDocumentSaved(documentId)
	{
		if (internal.m_closingDocuments.includes(documentId)){
			closeDocument(documentId);
		}

		let documentIndex = getDocumentIndexByDocumentId(documentId);
		if (documentIndex >= 0){
			let documentData = documentsModel.get(documentIndex).documentData;
			if (documentData && documentData.isNew){
				documentData.isNew = false
				documentsModel.setProperty(documentIndex, "isNew", false);
			}

			// documentsModel's "name" role is a static snapshot taken when the tab was
			// created (e.g. the "New service" placeholder passed to insertNewDocument()) -
			// nothing else ever refreshes it. Pull the confirmed name from the data
			// controller (its documentName is live-bound to the saved model, e.g.
			// serviceData.m_name) now that the save completed, so a freshly named/created
			// document doesn't keep showing its placeholder name forever.
			if (documentData && documentData.documentDataController){
				let confirmedName = documentData.documentDataController.getDocumentName();
				if (confirmedName !== undefined && confirmedName !== "" && confirmedName !== documentsModel.get(documentIndex).name){
					documentsModel.setProperty(documentIndex, "name", confirmedName);
				}
			}
		}

		documentManager.documentSaved(documentId);
	}


	// Looked up, not searched for.
	//
	// Every one of these used to walk the whole model calling get(i), which
	// builds a JavaScript wrapper for the row each time round. One open call
	// makes three such walks and closing them all makes one per document, so the
	// cost went up with the square of the number of tabs.
	//
	// The map is rebuilt whenever the row set changes rather than maintained by
	// hand at each call site - rows are appended, removed and reordered from
	// several places, and one that forgot to keep the map honest would be a far
	// worse problem than the scan ever was.
	property var documentIndexById: ({})

	function rebuildDocumentIndex(){
		let map = ({})
		for (let i = 0; i < documentsModel.count; i++){
			let documentData = documentsModel.get(i).documentData;
			if (documentData && documentData.documentId !== undefined){
				map[documentData.documentId] = i;
			}
		}

		documentIndexById = map;
	}

	onDocumentsCountChanged: rebuildDocumentIndex()

	function getDocumentIndexByDocumentId(documentId){
		let index = documentIndexById[documentId];
		if (index === undefined){
			return -1;
		}

		// The map can only be stale in one direction - a row that moved - so the
		// hit is confirmed before it is trusted, and a miss falls back to a scan.
		if (index < documentsModel.count){
			let documentData = documentsModel.get(index).documentData;
			if (documentData && documentData.documentId === documentId){
				return index;
			}
		}

		rebuildDocumentIndex();

		index = documentIndexById[documentId];

		return index === undefined ? -1 : index;
	}


	function getDocumentDataByView(view){
		for (let i = 0; i < documentsModel.count; i++){
			let documentData = documentsModel.get(i).documentData;
			if (documentData && documentData.view === view){
				return documentData;
			}
		}

		return null;
	}
	
	function documentIsNew(documentId){
		let documentIndex = getDocumentIndexByDocumentId(documentId);
		if (documentIndex >= 0){
			let documentData = documentsModel.get(documentIndex).documentData;
			if (documentData){
				return documentData.isNew
			}
		}
		
		return false
	}
	
	function documentIsDirty(documentId){
		let documentIndex = getDocumentIndexByDocumentId(documentId);
		if (documentIndex >= 0){
			let documentData = documentsModel.get(documentIndex).documentData;
			if (documentData){
				return documentData.isDirty
			}
		}
		
		return false
	}

	// soon
	function saveDirtyDocuments(beQuiet, ignoredPtr)
	{
	}


	/*!
		Close document by document index.

		\param      documentIndex    index of the document from the model of all open documents
		\param      force            if true - document will be closed without isDirty checking
	*/
	function closeDocumentByIndex(documentIndex, force)
	{
		if (documentIndex < 0 || documentIndex >= documentsModel.count){
			console.error("Unable to close document with index: ", documentIndex);

			return;
		}

		if (!force){
			force = false;
		}

		let documentData = documentsModel.get(documentIndex).documentData;

		if (documentData.isDirty && !force){
			let callback = function(result){
				if (result === true){
					internal.m_closingDocuments.push(documentData.documentId);
					documentManager.saveDocument(documentData.documentId);
				}
				else if (result === false){
					documentData.isDirty = false;

					documentManager.closeDocumentByIndex(documentIndex);
				}
			}
			
			tryCloseDirtyDocument(documentData.documentId, callback)

			// ModalDialogManager.openDialog(saveDialog, {}, "", callback);
		}
		else{
			let index = internal.m_closingDocuments.indexOf(documentData.documentId);
			if (index !== -1){
				internal.m_closingDocuments.splice(index, 1);
			}

			let documentId = documentData.documentId;
			documentData.destroy();

			documentsModel.remove(documentIndex);

			documentClosed(documentId);
		}
	}


	function closeDocument(documentId, force)
	{
		let index = getDocumentIndexByDocumentId(documentId);

		closeDocumentByIndex(index, force);
	}


	function documentIsValid(documentData, data){
		if (!documentData){
			return false;
		}

		if (!data){
			data = {}
		}

		if (documentData.view){
			data["editor"] = documentData.view;
		}

		return documentData.documentValidator.isValid(data);
	}

	function closeAllDocuments(){
		let openedDocumentIds = getOpenedDocumentIds()
		for (let i = 0; i < openedDocumentIds.length; ++i){
			closeDocument(openedDocumentIds[i], true)
		}
	}

	function getOpenedDocumentIds(){
		let result = []

		for (let i = 0; i < documentsModel.count; i++){
			let documentData = documentsModel.get(i).documentData;
			if (documentData && documentData.documentId){
				result.push(documentData.documentId);
			}
		}

		return result;
	}

	// The objects stored in the collection, without the new documents
	function getOpenedObjectIds(){
		return getOpenedDocumentIds().filter(function(documentId){
			return !documentIsNew(documentId)
		})
	}

	// Another user has changed the object: a document without unsaved changes shows the new state
	function followSourceRevision(objectId, revision){
		let documentData = getDocumentDataById(objectId)
		if (!documentData || documentData.isNew || documentData.isDirty || documentData.isSaving || !documentData.modelInitialized){
			return
		}

		let documentDataController = documentData.documentDataController
		if (documentDataController && documentDataController.followSourceRevision !== undefined){
			documentDataController.followSourceRevision(revision)
		}
	}

	function objectHasUnsavedChanges(objectId){
		return documentIsDirty(objectId)
	}

	// Returns the name of the closed document, an empty string if none was open
	function closeLostObject(objectId){
		if (getDocumentIndexByDocumentId(objectId) < 0){
			return ""
		}

		let documentName = getDocumentName(objectId)
		closeDocument(objectId, true)

		return documentName ? documentName : defaultDocumentName
	}

	function setupDocumentView(documentId, view){
		let documentData = getDocumentDataById(documentId)
		if (documentData){
			if (view.documentId !== undefined){
				view.documentId = documentId;
			}

			if (view.documentTypeId !== undefined){
				view.documentTypeId = getDocumentTypeId(documentId);
			}

			if (view.documentManager !== undefined){
				view.documentManager = documentManager;
			}

			documentData.view = view;

			delete documentManager.ownViewStates[documentId]
			applyObjectAccess(documentId)

			if (view.viewRegistered !== undefined){
				view.viewRegistered();
			}

			return true;
		}

		return false;
	}
	
	function setBlockUndoManager(documentId, isBlock){
		let documentIndex = getDocumentIndexByDocumentId(documentId);
		if (documentIndex >= 0){
			let documentData = documentsModel.get(documentIndex).documentData;
			if (documentData.undoManager){
				documentData.undoManager.setBlockingUpdateModel(isBlock)
			}
		}
	}
	
	function clearUndoManager(documentId){
		let documentIndex = getDocumentIndexByDocumentId(documentId);
		if (documentIndex >= 0){
			let documentData = documentsModel.get(documentIndex).documentData;
			if (documentData.undoManager){
				documentData.undoManager.resetUndo()
				return true
			}
		}
		
		return false
	}

	property Component singleDocumentDataComp: Component{
		QtObject {
			id: singleDocumentData;
			// index of the document in document manager
			property bool isNew: true;
			property string documentId;
			property string documentTypeId;
			property var documentDataController: null;
			property DocumentValidator documentValidator: DocumentValidator {};

			property UndoRedoManager undoManager: UndoRedoManager {
				onUndo: {
					singleDocumentData.checkDocumentModel();
					singleDocumentData.updateGui();
				}

				onRedo: {
					singleDocumentData.checkDocumentModel()
					singleDocumentData.updateGui();
				}

				onModelChanged: {
					let undoSteps = getAvailableUndoSteps();
					let redoSteps = getAvailableRedoSteps();

					if (singleDocumentData.view && singleDocumentData.view.commandsController){
						singleDocumentData.view.commandsController.setCommandIsEnabled("Undo", undoSteps > 0);
						singleDocumentData.view.commandsController.setCommandIsEnabled("Redo", redoSteps > 0);
					}
				}
			};

			property Component viewComp;
			property ViewBase view;
			// Changes of an invalid document are unsaved ones too: it only cannot be saved yet
			property bool isDirty: false;
			property bool isValid: true;
			property bool modelReceived: false;
			property bool modelInitialized: false;
			property bool viewRegistered: false;
			// The data controller reports load and save errors alike; this tells which one failed.
			property bool isSaving: false;

			Component.onDestruction: {
				if (documentDataController){
					documentDataController.destroy();
				}

				if (documentValidator){
					documentValidator.destroy();
				}

				if (undoManager){
					undoManager.destroy();
				}
			}

			onViewChanged: {
				viewRegistered = view != undefined && view != null
				
				if (viewRegistered && view.commandsDelegate){
					view.commandsDelegate.commandActivated.connect(singleDocumentData.viewCommandHandle);
				}

				if (modelReceived && !modelInitialized){
					initModelForView()
				}
			}

			function updateGui(){
				if (singleDocumentData.view){
					singleDocumentData.view.doUpdateGui();
				}
			}

			function updateModel(){
				if (singleDocumentData.view){
					singleDocumentData.view.doUpdateModel();
				}
			}

			function initModelForView(){
				console.log("initModelForView")
				if (!singleDocumentData.view){
					console.error("Unable to init model for view. Error: View is invalid")
					return;
				}

				if (!singleDocumentData.documentDataController || !singleDocumentData.documentDataController.documentModel){
					documentManager.documentOpeningFailed(singleDocumentData.documentId, qsTr("Internal error"))
					return;
				}
				
				let documentModel = singleDocumentData.documentDataController.documentModel;

				singleDocumentData.documentId = singleDocumentData.documentDataController.getDocumentId();

				singleDocumentData.blockingUpdateModel = true;

				singleDocumentData.view.model = documentModel;

				if (singleDocumentData.isNew){
					singleDocumentData.updateModel();
				}
				else{
					singleDocumentData.updateGui();
				}

				singleDocumentData.blockingUpdateModel = false;

				singleDocumentData.undoManager.registerModel(documentModel);
				singleDocumentData.documentValidator.documentModel = documentModel;

				singleDocumentData.modelInitialized = true
				singleDocumentData.modelConnections.target = singleDocumentData.documentDataController.documentModel
				singleDocumentData.modelConnections.enabled = true;

				singleDocumentData.syncCommandStates()
				
				documentManager.documentOpened(singleDocumentData.documentId)
			}

			// Otherwise Save/Undo/Redo keep the server defaults until the first change, and arrival order decides the toolbar.
			function syncCommandStates(){
				if (!singleDocumentData.view || !singleDocumentData.view.commandsController){
					return
				}

				let commandsController = singleDocumentData.view.commandsController
				commandsController.setCommandIsEnabled("Save", singleDocumentData.isDirty && singleDocumentData.isValid)
				commandsController.setCommandIsEnabled("Undo", singleDocumentData.undoManager.getAvailableUndoSteps() > 0)
				commandsController.setCommandIsEnabled("Redo", singleDocumentData.undoManager.getAvailableRedoSteps() > 0)
			}

			property Connections dataControllerConnections: Connections {
				target: singleDocumentData.documentDataController;

				function onSaved(documentId){
					singleDocumentData.isSaving = false;
					singleDocumentData.isDirty = false;

					let documentModel = singleDocumentData.documentDataController.documentModel;
					if (singleDocumentData.undoManager){
						singleDocumentData.undoManager.setStandardModel(documentModel);
					}

					documentManager.onDocumentSaved(documentId);
				}

				function onModelChanged(){
					// The model is destroyed with its collection view (a page rebuilt after an organization switch): nothing arrived
					if (!singleDocumentData.documentDataController.documentModel){
						return
					}

					singleDocumentData.modelReceived = true

					if (singleDocumentData.viewRegistered){
						singleDocumentData.initModelForView()
					}
				}

				// A failed save reported as a failed opening left the save overlay on.
				function onError(message, type){
					if (singleDocumentData.isSaving){
						singleDocumentData.isSaving = false
						documentManager.documentSavingFailed(singleDocumentData.documentId, message ? message : qsTr("Internal error"))
						return
					}

					documentManager.documentOpeningFailed(singleDocumentData.documentId, message ? message : qsTr("Internal error"))
				}
			}

			property Connections modelConnections: Connections {
				enabled: false;

				function onModelChanged(){
					if (singleDocumentData.blockingUpdateModel){
						return;
					}

					if (singleDocumentData.undoManager && singleDocumentData.undoManager.isTransaction()){
						return;
					}
					// A document stays unsaved until it is saved or its changes are undone: its content is compared once
					singleDocumentData.isValid = documentManager.documentIsValid(singleDocumentData)
					if (!singleDocumentData.isDirty){
						singleDocumentData.checkDocumentModel()
					}
				}
			}

			property bool blockingUpdateModel: false;

			onBlockingUpdateModelChanged: {
				if (undoManager){
					undoManager.setBlockingUpdateModel(blockingUpdateModel);
				}
			}

			signal viewAdded(var view);
			signal viewRemoved(var view);

			onDocumentIdChanged: {
				if (documentDataController){
					documentDataController.documentId = documentId;
				}
			}

			function updateSaveCommand(){
				if (view && view.commandsController){
					view.commandsController.setCommandIsEnabled("Save", isDirty && isValid);
				}
			}

			onIsValidChanged: {
				updateSaveCommand()
			}

			onIsDirtyChanged: {
				updateSaveCommand()

				if (documentDataController && documentDataController.isModelChanged !== undefined){
					documentDataController.isModelChanged = isDirty
				}

				documentManager.documentIsDirtyChanged(documentId, isDirty);
			}

			// Processing commands that came from the view
			function viewCommandHandle(commandId){
				if (singleDocumentData.undoManager){
					singleDocumentData.undoManager.commandHandle(commandId);
				}
				singleDocumentData.commandHandle(commandId);
			}

			function commandHandle(commandId){
				if (!documentManager){
					return;
				}

				if (commandId === "Close"){
					documentManager.closeDocument(documentId);
				}
				else if (commandId === "Save"){
					documentManager.saveDocument(documentId);
				}
			}

			// Asked of the undo manager, which already keeps the saved state as
			// JSON. It used to hold a deep copy of the model instead and compare
			// the two by walking both trees property by property - on every
			// change, on top of the serialisation the undo history was doing at
			// the same moment.
			function checkDocumentModel(){
				if (!undoManager){
					return
				}

				let documentModel = singleDocumentData.documentDataController.documentModel
				if (!documentModel){
					return
				}

				isValid = documentManager.documentIsValid(singleDocumentData)
				isDirty = undoManager.isModifiedFrom(documentModel)
			}
		}
	}

	property Component defaultDataController: Component {
		DocumentDataController {}
	}

	property QtObject internal: QtObject {
		property var m_registeredView: ({});
		property var m_registeredDataControllers: ({});
		property var m_registeredValidators: ({});
		property var m_closingDocuments: [];
	}
}
