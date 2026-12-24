import QtQuick 2.12
import Acf 1.0
import imtcontrols 1.0

QtObject {
	id: root

	// Override properties: assign a function to replace the default
	// implementation of the corresponding operation in subclasses.
	// The override receives the same arguments as the original function.
	// Use the handle* helper functions below to process responses.
	property var getOpenedDocumentListOverride: null
	property var openDocumentOverride: null
	property var createDocumentOverride: null
	property var saveDocumentOverride: null
	property var closeDocumentOverride: null
	property var doUndoOverride: null
	property var doRedoOverride: null
	property var getUndoInfoOverride: null

	// Closed here, not yet closed on the server: documentId -> objectId. Lists and notifications do not bring them back.
	property var __serverClosingDocuments: ({})

	signal startGetOpenedDocumentList()
	signal openedDocumentListReceived(var documentListInfo)
	signal openedDocumentListReceiveFailed(string message)

	// Emitted once, the first time this service is bound to a real view.
	signal documentServiceActivated()

	signal startOpenDocument(string documentId, string typeId)
	signal documentOpened(string documentId, string typeId)
	signal openDocumentFailed(string documentId, string message)

	signal startCloseDocument(string documentId)
	signal documentClosed(string documentId)
	signal closeDocumentFailed(string documentId, string message)
	// The document stays open: the user cancelled the close, or the save before it was refused or failed
	signal closeDocumentCancelled(string documentId)
	// The server no longer has the document; emitted right before documentClosed().
	signal documentLost(string documentId, string documentName)

	signal startSaveDocument(string documentId)
	signal saveDocumentFailed(string documentId, string message)
	signal documentSaved(string documentId)

	signal startCreateDocument(string typeId)
	signal createDocumentFailed(string typeId, string message)
	signal documentCreated(string documentId, string typeId)

	signal startUndo(string documentId, int steps)
	signal undoDone(string documentId)
	signal undoFailed(string documentId, string message)

	signal startRedo(string documentId, int steps)
	signal redoDone(string documentId)
	signal redoFailed(string documentId, string message)

	signal startResetUndo(string documentId)
	signal resetUndoDone(string documentId)
	signal resetUndoFailed(string documentId, string message)

	signal requestDocumentName(string documentId, string typeId)
	signal documentNameChanged(string documentId, string oldName, string newName)
	signal documentIsDirtyChanged(string documentId, bool isDirty)
	signal documentIsReadOnlyChanged(string documentId)

	signal startUndoInfoReceive(string documentId)
	signal undoInfoReceived(string documentId, int availableUndoSteps, int availableRedoSteps, bool isDirty)
	signal undoInfoReceiveFailed(string documentId, string message)

	// typeOperation: NewDocumentCreated, DocumentOpened, DocumentChanged, DocumentSaved, DocumentClosed
	// DocumentChanged only: sourceId - what made the change (see DocumentRepresentationController.updateDocumentFromRepresentation), empty if unknown;
	// changeIds - the changed parts of the document, empty when unknown (see DocumentRepresentationController.isUpdateRequired)
	signal documentManagerChanged(string typeOperation, string objectId, string documentId, string documentName, string sourceId, var changeIds)
	signal documentDataLoaded(string documentId)
	signal startUpdateRepresentation(string documentId, var representation)
	signal documentRepresentationUpdated(string documentId, var representation)
	signal updateRepresentationFailed(string documentId, string message)
	signal updateDocumentFailed(string documentId, string message)
	signal documentGuiUpdated(string documentId, var representation)

	// callback(undefined) - cancel, callback(false) - close, callback(true) - save and close
	signal tryCloseDirtyDocument(string documentId, var callback)

	signal documentViewRegistered(string typeId, string viewTypeId)

	signal documentAlreadyOpened(string documentId, string typeId)

	// Emitted once per document when it is fully ready for work:
	//   - the document data has finished loading on the server,
	//   - at least one view instance has been registered for the document,
	//   - the representation has been received from the server, if a visible view
	//     needs it (a new document needs it only with requestRepresentationOnCreate).
	// representationController belongs to the first registered view (null if it has none).
	signal documentReady(string documentId, string typeId, bool isNew, var representationController)

	onDocumentRepresentationUpdated: {
		let index = getDocumentIndexByDocumentId(documentId)
		if (index >= 0){
			__internal.openedDocuments[index].representationReceived = true
			__internal.maybeEmitDocumentReady(documentId)
		}
	}

	onDocumentSaved: {
		setDocumentIsNew(documentId, false)
	}

	onUndoInfoReceived: {
		let index = getDocumentIndexByDocumentId(documentId)
		if (index >= 0){
			__internal.openedDocuments[index].undoStepCount = availableUndoSteps
		}
		setDocumentIsDirty(documentId, isDirty)
	}

	onStartCloseDocument: {
		let index = getDocumentIndexByDocumentId(documentId)
		if (index >= 0){
			__internal.openedDocuments[index].isClosing = true
		}
	}

	onDocumentClosed: {
		__internal.removeDocumentData(documentId)
	}

	onCloseDocumentFailed: {
		let index = getDocumentIndexByDocumentId(documentId)
		if (index >= 0){
			__internal.openedDocuments[index].isClosing = false
		}
	}

	onDocumentCreated: {
		__internal.createDocumentData(documentId, typeId, true)
	}

	onDocumentOpened: {
		__internal.createDocumentData(documentId, typeId, false)
	}

	function openDocument(objectTypeId, objectId){
		console.warn("openDocument() should be implemented in a subclass")
	}

	// A document another organization shared for viewing only opens read-only; a system document gets its own alert,
	// since it was not shared: only the superuser changes it
	function setObjectReadOnly(objectId, readOnly, isSystem){
		if (!objectId){
			return
		}

		let wasReadOnly = isObjectReadOnly(objectId)
		let wasSystem = isObjectSystem(objectId)

		if (readOnly){
			__internal.readOnlyObjectIds[objectId] = true
		}
		else{
			delete __internal.readOnlyObjectIds[objectId]
		}

		if (readOnly && isSystem === true){
			__internal.systemObjectIds[objectId] = true
		}
		else{
			delete __internal.systemObjectIds[objectId]
		}

		if (wasReadOnly !== isObjectReadOnly(objectId) || wasSystem !== isObjectSystem(objectId)){
			for (let i = 0; i < __internal.openedDocuments.length; ++i){
				let documentData = __internal.openedDocuments[i]
				if (documentData.objectId === objectId || documentData.id === objectId){
					documentData.applyObjectAccess()
				}
			}
		}
	}

	function isObjectSystem(objectId){
		return objectId !== "" && __internal.systemObjectIds[objectId] === true
	}

	function isObjectReadOnly(objectId){
		return objectId !== "" && __internal.readOnlyObjectIds[objectId] === true
	}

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

	function createDocument(typeId, proposedSourceDocumentId){
		console.warn("createDocument() should be implemented in a subclass")
	}

	function saveDocument(documentId){
		console.warn("saveDocument() should be implemented in a subclass")
	}

	function setDocumentSaveNameResolver(documentId, resolver){
		if (!documentId){
			return
		}
		if (typeof resolver === "function"){
			__internal.documentSaveNameResolvers[documentId] = resolver
		}
		else{
			delete __internal.documentSaveNameResolvers[documentId]
		}
	}

	function clearDocumentSaveNameResolver(documentId){
		if (!documentId){
			return
		}
		delete __internal.documentSaveNameResolvers[documentId]
	}

	function resolveDocumentNameForSave(documentId, fallbackName){
		let resolvedName = fallbackName || ""
		if (!documentId){
			return resolvedName
		}

		let resolver = __internal.documentSaveNameResolvers[documentId]
		if (typeof resolver === "function"){
			let dynamicName = resolver(documentId)
			if (dynamicName){
				resolvedName = dynamicName
			}
		}

		return resolvedName
	}

	// force - closes without asking about unsaved changes
	function closeDocument(documentId, force){
		console.warn("closeDocument() should be implemented in a subclass")
	}

	// Closes the document as closeDocument() does: callback(true) once it is closed, callback(false) when it stays open
	function tryCloseDocument(documentId, callback){
		if (!documentIsOpened(documentId)){
			callback(true)
			return
		}

		let finish = null
		let closedFunc = function(closedDocumentId){
			if (closedDocumentId === documentId){
				finish(true)
			}
		}
		let cancelledFunc = function(cancelledDocumentId){
			if (cancelledDocumentId === documentId){
				finish(false)
			}
		}
		let failedFunc = function(failedDocumentId, message){
			if (failedDocumentId === documentId){
				finish(false)
			}
		}
		finish = function(closed){
			documentClosed.disconnect(closedFunc)
			closeDocumentCancelled.disconnect(cancelledFunc)
			closeDocumentFailed.disconnect(failedFunc)
			callback(closed)
		}

		documentClosed.connect(closedFunc)
		closeDocumentCancelled.connect(cancelledFunc)
		closeDocumentFailed.connect(failedFunc)
		closeDocument(documentId)
	}

	function doUndo(documentId, steps){
		console.warn("doUndo() should be implemented in a subclass")
	}

	function doRedo(documentId, steps){
		console.warn("doRedo() should be implemented in a subclass")
	}

	function resetUndo(documentId){
		console.warn("resetUndo() should be implemented in a subclass")
	}

	function getDefaultDocumentName(){
		return qsTr("<no name>")
	}

	function getUndoInfo(documentId){
		console.warn("getUndoInfo() should be implemented in a subclass")
	}

	function getOpenedDocumentList(){
		console.warn("getOpenedDocumentList() should be implemented in a subclass")
	}

	function getOpenedDocumentIds(){
		let retVal = []

		for (let i = 0; i < __internal.openedDocuments.length; ++i){
			retVal.push(__internal.openedDocuments[i].id)
		}

		return retVal
	}

	// The objects stored in the collection, without the new documents
	function getOpenedObjectIds(){
		let retVal = []

		for (let i = 0; i < __internal.openedDocuments.length; ++i){
			let documentData = __internal.openedDocuments[i]
			if (!documentData.isNew && documentData.objectId !== ""){
				retVal.push(documentData.objectId)
			}
		}

		return retVal
	}

	function objectHasUnsavedChanges(objectId){
		return documentIsDirty(getDocumentIdByObjectId(objectId))
	}

	// Returns the name of the closed document, an empty string if none was open
	function closeLostObject(objectId){
		let documentId = getDocumentIdByObjectId(objectId)
		if (documentId === ""){
			return ""
		}

		let documentName = getDocumentName(documentId)
		closeDocument(documentId, true)

		return documentName !== "" ? documentName : getDefaultDocumentName()
	}

	function registerDocumentViewData(documentTypeId, viewTypeId, viewEditorComp, representationControllerComp){
		let obj = {"viewTypeId": viewTypeId, "viewEditorComp": viewEditorComp, "representationControllerComp": representationControllerComp}

		if (documentTypeId in __internal.documentTypeEditors){
			let registeredViews = __internal.documentTypeEditors[documentTypeId]
			for (let i = 0; i < registeredViews.length; ++i){
				if (registeredViews[i].viewTypeId === viewTypeId){
					console.error("Unable to register view with type-ID '"+viewTypeId+"' for document type: '"+documentTypeId+"'. Error: View already registered")
					return
				}
			}

			__internal.documentTypeEditors[documentTypeId].push(obj)
		}
		else{
			__internal.documentTypeEditors[documentTypeId] = [obj]
		}

		documentViewRegistered(documentTypeId, viewTypeId)
	}

	function getDocumentEditorFactory(documentTypeId, viewTypeId){
		if (!viewTypeId){
			viewTypeId = ""
		}

		if (documentTypeId in __internal.documentTypeEditors){
			let viewArr = __internal.documentTypeEditors[documentTypeId]
			for (let i = 0; i < viewArr.length; ++i){
				if (viewTypeId === "" || viewArr[i].viewTypeId === viewTypeId){
					return viewArr[i].viewEditorComp
				}
			}
		}

		return null
	}

	function getDocumentRepresentationControllerFactory(documentTypeId, viewTypeId){
		if (!viewTypeId){
			viewTypeId = ""
		}

		if (documentTypeId in __internal.documentTypeEditors){
			let viewArr = __internal.documentTypeEditors[documentTypeId]
			for (let i = 0; i < viewArr.length; ++i){
				if (viewTypeId === "" || viewArr[i].viewTypeId === viewTypeId){
					return viewArr[i].representationControllerComp
				}
			}
		}

		return null
	}

	function documentIsNew(documentId){
		let index = getDocumentIndexByDocumentId(documentId)
		if (index < 0){
			return true
		}

		return __internal.openedDocuments[index].isNew
	}

	function setDocumentIsNew(documentId, isNew){
		let index = getDocumentIndexByDocumentId(documentId)
		if (index < 0){
			return
		}

		__internal.openedDocuments[index].isNew = isNew
	}

	function getSupportedDocumentTypeIds(){
		return Object.keys(__internal.documentTypeEditors)
	}

	function getDocumentIdByView(view){
		for (let i = 0; i < __internal.openedDocuments.length; ++i){
			let documentData = __internal.openedDocuments[i]

			let views = documentData.views
			let viewTypeIds = Object.keys(views)
			for (let j = 0; j < viewTypeIds.length; ++j){
				if (views[viewTypeIds[j]] === view){
					return documentData.id
				}
			}
		}

		return ""
	}

	function getSupportedDocumentViewTypeIds(documentTypeId){
		if (!(documentTypeId in __internal.documentTypeEditors)){
			return []
		}

		let viewTypeIds = []

		let viewArr = __internal.documentTypeEditors[documentTypeId]
		for (let i = 0; i < viewArr.length; ++i){
			viewTypeIds.push(viewArr[i].viewTypeId)
		}

		return viewTypeIds
	}

	function getDocumentTypeId(documentId){
		for (let i = 0; i < __internal.openedDocuments.length; ++i){
			let documentData = __internal.openedDocuments[i]
			if (documentData.id === documentId){
				return documentData.typeId
			}
		}

		return ""
	}

	function documentIsOpened(documentId){
		let index = getDocumentIndexByDocumentId(documentId)
		return index >= 0
	}

	function documentIsClosingOnServer(documentId){
		return root.__serverClosingDocuments[documentId] !== undefined
	}

	function updateDocumentRepresentation(documentId){
		let index = getDocumentIndexByDocumentId(documentId)
		if (index >= 0){
			__internal.openedDocuments[index].documentDecorator.updateRepresentationForAllViews()
		}
	}

	// False while a view of the document refuses to be saved (see DocumentDecorator.viewsAcceptSave()).
	function documentViewsAcceptSave(documentId){
		let index = getDocumentIndexByDocumentId(documentId)
		if (index < 0){
			return true
		}

		return __internal.openedDocuments[index].documentDecorator.viewsAcceptSave()
	}

	// Writes the GUI state of the document views to the document.
	function commitDocumentChanges(documentId){
		let index = getDocumentIndexByDocumentId(documentId)
		if (index < 0){
			return
		}

		__internal.openedDocuments[index].documentDecorator.commitChanges()
	}

	function setDocumentObjectId(documentId, objectId){
		let index = getDocumentIndexByDocumentId(documentId)
		if (index < 0){
			__internal.cachedDocumentObjectIds[documentId] = objectId
			return
		}

		__internal.openedDocuments[index].objectId = objectId
	}

	function getDocumentIdByObjectId(objectId){
		for (let i = 0; i < __internal.openedDocuments.length; ++i){
			let documentData = __internal.openedDocuments[i]
			if (documentData.objectId === objectId){
				return documentData.id
			}
		}

		return ""
	}

	// Returns the collection-objectId associated with a given documentId
	// (symmetric to setDocumentObjectId). Returns "" if the document is unknown
	// or has no associated objectId (e.g. a freshly created, unsaved document).
	function getDocumentObjectId(documentId){
		let index = getDocumentIndexByDocumentId(documentId)
		if (index < 0){
			return ""
		}

		return __internal.openedDocuments[index].objectId
	}

	function getDocumentIndexByDocumentId(documentId){
		for (let i = 0; i < __internal.openedDocuments.length; ++i){
			let documentData = __internal.openedDocuments[i]
			if (documentData.id === documentId){
				return i
			}
		}

		return -1
	}

	function setDocumentName(documentId, name){
		let index = getDocumentIndexByDocumentId(documentId)
		if (index < 0){
			__internal.cachedDocumentNames[documentId] = name
			return ""
		}

		let oldName = __internal.openedDocuments[index].name
		__internal.openedDocuments[index].name = name

		documentNameChanged(documentId, oldName, name)
	}

	function getDocumentName(documentId){
		let index = getDocumentIndexByDocumentId(documentId)
		if (index < 0){
			return ""
		}

		return __internal.openedDocuments[index].name
	}

	function documentHasPendingUpdates(documentId){
		let index = getDocumentIndexByDocumentId(documentId)
		let decorator = index >= 0 ? __internal.openedDocuments[index].documentDecorator : null
		return decorator ? decorator.hasPendingDocumentUpdates() : false
	}

	function documentIsDirty(documentId){
		let index = getDocumentIndexByDocumentId(documentId)
		if (index < 0){
			return false
		}

		return __internal.openedDocuments[index].isDirty
	}

	// A new document nobody has edited yet: the server keeps it dirty, yet closing it loses nothing
	function documentIsUntouchedNew(documentId){
		let index = getDocumentIndexByDocumentId(documentId)
		if (index < 0){
			return false
		}

		let docData = __internal.openedDocuments[index]
		return docData.isNew && docData.undoStepCount === 0
	}

	// A read-only document (e.g. opened from an object revision) can only be closed.
	// The flag comes from the server only (DocumentInfo.isReadOnly).
	function documentIsReadOnly(documentId){
		return __internal.readOnlyDocumentIds[documentId] === true
	}

	function documentIsClosing(documentId){
		let index = getDocumentIndexByDocumentId(documentId)
		if (index < 0){
			return false
		}

		return __internal.openedDocuments[index].isClosing
	}

	// A view of the document shows the reason why it could not be read
	function isLoadErrorShown(documentId){
		let index = getDocumentIndexByDocumentId(documentId)
		let decorator = index >= 0 ? __internal.openedDocuments[index].documentDecorator : null

		return !!decorator && decorator.isLoadErrorShown()
	}

	function documentIsLoading(documentId){
		let index = getDocumentIndexByDocumentId(documentId)
		if (index < 0){
			return false
		}

		return __internal.openedDocuments[index].isLoading
	}

	function setDocumentIsLoading(documentId, isLoading){
		let index = getDocumentIndexByDocumentId(documentId)
		if (index < 0){
			if (!isLoading){
				__internal.pendingDataLoaded[documentId] = true
			}
			return
		}

		let docData = __internal.openedDocuments[index]
		if (docData.isClosing || docData.isLoading === isLoading){
			return
		}

		docData.isLoading = isLoading

		if (isLoading){
			if (documentId in __internal.pendingDataLoaded){
				delete __internal.pendingDataLoaded[documentId]
				docData.isLoading = false
				isLoading = false
			}
		}

		if (!isLoading){
			let decorator = docData.documentDecorator
			for (let i = 0; i < decorator.registeredViews.length; ++i){
				if (decorator.representationRequired(i, docData.isNew)){
					decorator.updateRepresentation(i)
				}
				else{
					decorator.releaseView(i)
				}
			}
			documentDataLoaded(documentId)
			__internal.maybeEmitDocumentReady(documentId)
		}
	}

	function setDocumentIsDirty(documentId, isDirty){
		let index = getDocumentIndexByDocumentId(documentId)
		if (index < 0){
			return
		}

		__internal.openedDocuments[index].isDirty = isDirty

		documentIsDirtyChanged(documentId, isDirty)
	}

	function getViewTypeIdByViewFactory(documentTypeId, viewFactory){
		if (documentTypeId in __internal.documentTypeEditors){
			let editors = __internal.documentTypeEditors[documentTypeId]
			for (let i = 0; i < editors.length; ++i){
				if (editors[i].viewEditorComp === viewFactory){
					return editors[i].viewTypeId
				}
			}
		}

		return ""
	}

	function getDocumentViewInstance(documentId, viewTypeId){
		let index = getDocumentIndexByDocumentId(documentId)
		if (index < 0){
			console.error("Unable to get view for document '"+documentId+"'. Error: Document not found")
			return null
		}

		if (!viewTypeId){
			viewTypeId = ""
		}

		let viewTypeIds = Object.keys(__internal.openedDocuments[index].views)
		if (viewTypeIds.includes(viewTypeId)){
			return __internal.openedDocuments[index].views[viewTypeId]
		}

		if (viewTypeId === "" && viewTypeIds.length > 0){
			return __internal.openedDocuments[index].views[viewTypeIds[0]]
		}

		console.error("Unable to get view for document '"+documentId+"'. Error: View '"+viewTypeId+"' not found")
		return null
	}

	function onViewInstanceCreated(documentId, view, viewTypeId){
		if (!viewTypeId){
			viewTypeId = ""
		}

		let index = getDocumentIndexByDocumentId(documentId)
		if (index < 0){
			return
		}

		if (viewTypeId === ""){
			let documentTypeId = getDocumentTypeId(documentId)
			let viewTypeIds = getSupportedDocumentViewTypeIds(documentTypeId)

			if (viewTypeIds.length > 0){
				viewTypeId = viewTypeIds[0]
			}
		}

		__internal.openedDocuments[index].addView(viewTypeId, view)
		__internal.maybeEmitDocumentReady(documentId)
	}

	// A view the editor of the document creates itself, e.g. a page of the editor: the hosts do not create it, so it brings its representation controller
	function onEmbeddedViewCreated(documentId, view, viewTypeId, representationControllerComp){
		let index = getDocumentIndexByDocumentId(documentId)
		if (index < 0 || !view || !viewTypeId || !representationControllerComp){
			console.error("Unable to add embedded view '" + viewTypeId + "' to document '" + documentId + "'")
			return
		}

		__internal.openedDocuments[index].embeddedControllerComps[viewTypeId] = representationControllerComp
		__internal.openedDocuments[index].addView(viewTypeId, view)
	}

	function getDocumentServiceActiveView(){
		return __internal.documentManagerActiveView
	}

	function setDocumentServiceActiveView(view){
		let wasActive = __internal.documentManagerActiveView !== null
		__internal.documentManagerActiveView = view
		if (!wasActive && view !== null){
			root.documentServiceActivated()
		}
	}

	function setAutoNamedTypeId(typeId, hasProvider){
		__internal.autoNamedTypeIds[typeId] = hasProvider
	}

	function hasDocumentNameProvider(typeId){
		return typeId in __internal.autoNamedTypeIds && __internal.autoNamedTypeIds[typeId]
	}

	// ---- Response handler API ----
	// Call these from custom override implementations or onFinished handlers
	// to apply the standard DocumentService state transitions.

	// isDataLoaded === true: the server already has the data, no DocumentDataLoaded notification is awaited.
	// isReadOnly === true: the document can only be closed (e.g. it was opened from an object revision).
	function handleDocumentOpened(documentId, objectId, objectTypeId, documentName, hasNameProvider, isDirty, isDataLoaded, isReadOnly){
		setAutoNamedTypeId(objectTypeId, hasNameProvider)
		if (isReadOnly === true){
			let wasReadOnly = documentIsReadOnly(documentId)
			__internal.readOnlyDocumentIds[documentId] = true
			if (!wasReadOnly)
				documentIsReadOnlyChanged(documentId)
		}
		setDocumentName(documentId, documentName)

		// The document may already be known locally, e.g. when the
		// DocumentOpened subscription notification arrives before the
		// OpenDocument response. In this case only the state is refreshed,
		// the documentOpened signal must not be emitted a second time.
		if (documentIsOpened(documentId)){
			setDocumentObjectId(documentId, objectId)
			if (isDirty)
				setDocumentIsDirty(documentId, true)
			if (isDataLoaded === true)
				setDocumentIsLoading(documentId, false)
			return
		}

		if (isDataLoaded === true)
			__internal.pendingDataLoaded[documentId] = true

		__internal.createDocumentData(documentId, objectTypeId, false)
		setDocumentObjectId(documentId, objectId)
		setDocumentIsLoading(documentId, true)
		documentOpened(documentId, objectTypeId)
		if (isDirty)
			setDocumentIsDirty(documentId, true)
	}

	// isDataLoaded === false: the document is still being created on the server,
	// loading finishes with the DocumentDataLoaded notification.
	function handleDocumentCreated(documentId, objectTypeId, documentName, hasNameProvider, proposedObjectId, isDirty, isDataLoaded){
		setAutoNamedTypeId(objectTypeId, hasNameProvider)
		setDocumentName(documentId, documentName)

		// See handleDocumentOpened(): the NewDocumentCreated notification may
		// be processed before the CreateNewDocument response.
		if (documentIsOpened(documentId)){
			if (proposedObjectId && proposedObjectId !== "")
				setDocumentObjectId(documentId, proposedObjectId)
			if (isDirty)
				setDocumentIsDirty(documentId, true)
			if (isDataLoaded !== false)
				setDocumentIsLoading(documentId, false)
			return
		}

		__internal.createDocumentData(documentId, objectTypeId, true)
		if (proposedObjectId && proposedObjectId !== "")
			setDocumentObjectId(documentId, proposedObjectId)
		setDocumentIsLoading(documentId, true)
		documentCreated(documentId, objectTypeId)
		if (isDirty)
			setDocumentIsDirty(documentId, true)
		if (isDataLoaded !== false)
			setDocumentIsLoading(documentId, false)
	}

	// Applies a DocumentOpened notification received over the subscription, so
	// that a document opened in another session of the same user is opened here
	// as well. Documents which are already known locally are ignored.
	function reflectRemoteDocumentOpened(documentId, objectId, objectTypeId, documentName, hasNameProvider, isDirty){
		if (!documentId || !objectTypeId){
			return
		}

		if (documentIsOpened(documentId) || documentIsClosingOnServer(documentId)){
			return
		}

		let resolvedNameProvider = (hasNameProvider === undefined) ? hasDocumentNameProvider(objectTypeId) : hasNameProvider

		handleDocumentOpened(documentId, objectId || "", objectTypeId, documentName || "", resolvedNameProvider, isDirty === true)
	}

	// Applies a NewDocumentCreated notification received over the subscription
	// (symmetric to reflectRemoteDocumentOpened()).
	function reflectRemoteDocumentCreated(documentId, objectId, objectTypeId, documentName, hasNameProvider, isDirty){
		if (!documentId || !objectTypeId){
			return
		}

		if (documentIsOpened(documentId) || documentIsClosingOnServer(documentId)){
			return
		}

		let resolvedNameProvider = (hasNameProvider === undefined) ? hasDocumentNameProvider(objectTypeId) : hasNameProvider

		handleDocumentCreated(documentId, objectTypeId, documentName || "", resolvedNameProvider, objectId || "", isDirty === true, false)
	}

	function handleSaveDocumentResult(documentId, status, message, documentName){
		if (status === "Success"){
			documentSaved(documentId)
			if (documentName !== undefined && documentName !== ""){
				setDocumentName(documentId, documentName)
			}
		}
		else{
			let msg = (message !== undefined && message !== "") ? message : status
			saveDocumentFailed(documentId, msg)
		}
	}

	// Closed in another session or the server lost its documents, e.g. after a restart.
	function handleDocumentLost(documentId){
		if (!documentIsOpened(documentId)){
			return
		}

		documentLost(documentId, getDocumentName(documentId))
		documentClosed(documentId)
	}

	function handleCloseDocumentResult(documentId, status){
		if (status === "Success"){
			documentClosed(documentId)
		}
		else{
			let msg = status
			if (status === "InvalidUserId") msg = qsTr("Invalid user-ID")
			else if (status === "InvalidDocumentId") msg = qsTr("Invalid document-ID")
			else if (status === "Failed") msg = qsTr("Close document failed")
			closeDocumentFailed(documentId, msg)
		}
	}

	function handleUndoResult(documentId, status){
		if (status === "Success"){
			undoDone(documentId)
		}
		else{
			let msg = status
			if (status === "InvalidUserId") msg = qsTr("Invalid user-ID")
			else if (status === "InvalidDocumentId") msg = qsTr("Invalid document-ID")
			else if (status === "Failed") msg = qsTr("Undo failed")
			else if (status === "InvalidStepCount") msg = qsTr("Invalid step count")
			undoFailed(documentId, msg)
		}
	}

	function handleRedoResult(documentId, status){
		if (status === "Success"){
			redoDone(documentId)
		}
		else{
			let msg = status
			if (status === "InvalidUserId") msg = qsTr("Invalid user-ID")
			else if (status === "InvalidDocumentId") msg = qsTr("Invalid document-ID")
			else if (status === "Failed") msg = qsTr("Redo failed")
			else if (status === "InvalidStepCount") msg = qsTr("Invalid step count")
			redoFailed(documentId, msg)
		}
	}

	property QtObject __internal: QtObject {
		property var documentTypeEditors: ({}) // DocumentTypeId -> [{View Type 1}, {View Type 2}]
		property var openedDocuments: [] // Array of objects {id, name, model, view, isDirty}
		property var cachedDocumentNames: ({}) // DocumentId -> Name
		property var cachedDocumentObjectIds: ({}) // DocumentId -> ObjectId
		property var readOnlyDocumentIds: ({}) // DocumentId -> true for documents the server opened read-only
		property var documentSaveNameResolvers: ({}) // DocumentId -> function(documentId): string
		property var pendingDataLoaded: ({}) // DocumentId -> true for early DocumentDataLoaded notifications
		property var autoNamedTypeIds: ({}) // TypeId -> true for types with automatic name providers
		property var documentManagerActiveView: null
		property var readyEmitted: ({}) // DocumentId -> true once documentReady has been emitted
		property var readOnlyObjectIds: ({}) // ObjectId -> true for documents shared for viewing only
		property var systemObjectIds: ({}) // ObjectId -> true for system documents opened for viewing only

		property Component documentDataFactory: Component{ 
			QtObject{
				id: documentData

				property string id
				property string typeId
				property string name
				property string objectId: ""
				property bool isDirty: false
				property bool isNew: true
				property int undoStepCount: 0
				property bool isLoading: false
				property bool isClosing: false
				property bool representationReceived: false
				property var views: ({})
				// ViewTypeId -> representation controller factory of an embedded view (see onEmbeddedViewCreated)
				property var embeddedControllerComps: ({})
				property DocumentDecorator documentDecorator: DocumentDecorator {
					documentId: documentData.id
					documentName: documentData.name
					documentTypeId: documentData.typeId
					documentManager: root

					// Emitted after a representation request started on show is already counted.
					onViewVisibilityChanged: {
						root.__internal.maybeEmitDocumentReady(documentData.id)
					}

					onViewUnregistered: {
						// Closing the document: the web runtime has already destroyed its views map.
						if (!documentData.views){
							return
						}

						let viewTypeIds = Object.keys(documentData.views)
						for (let i = 0; i < viewTypeIds.length; ++i){
							if (documentData.views[viewTypeIds[i]] === view){
								delete documentData.views[viewTypeIds[i]]
								delete documentData.ownViewStates[viewTypeIds[i]]
							}
						}
					}
				}

				property var ownViewStates: ({}) // ViewTypeId -> state of the view before its document became read-only

				signal viewAdded(string viewTypeId, var view)

				function applyObjectAccess(){
					let readOnly = root.isObjectReadOnly(objectId) || root.isObjectReadOnly(id)
					let isSystem = root.isObjectSystem(objectId) || root.isObjectSystem(id)

					let viewTypeIds = Object.keys(views)
					for (let i = 0; i < viewTypeIds.length; ++i){
						let view = views[viewTypeIds[i]]
						let ownState = ownViewStates[viewTypeIds[i]]
						if (readOnly){
							if (!ownState){
								ownViewStates[viewTypeIds[i]] = {"readOnly": view.readOnly === true, "commandsPanelVisible": view.commandsPanelVisible}
							}
							view.readOnly = true
							if (view.commandsPanelVisible !== undefined){
								view.commandsPanelVisible = false
							}
							if (typeof view.setAlertPanel === "function"){
								view.setAlertPanel(isSystem ? root.systemAlertComp : root.readOnlyAlertComp)
							}
						}
						else if (ownState){
							delete ownViewStates[viewTypeIds[i]]
							view.readOnly = ownState.readOnly
							if (ownState.commandsPanelVisible !== undefined){
								view.commandsPanelVisible = ownState.commandsPanelVisible
							}
							if (typeof view.setAlertPanel === "function"){
								view.setAlertPanel(undefined)
							}
						}
					}
				}

				onViewAdded: {
					let representationControllerFactory = viewTypeId in embeddedControllerComps
								? embeddedControllerComps[viewTypeId]
								: root.getDocumentRepresentationControllerFactory(typeId, viewTypeId)
					if (representationControllerFactory === null){
						console.error("Unable to register view '"+viewTypeId+"' to document '"+id+"'")
						return
					}

					let representationController = representationControllerFactory.createObject(documentData)
					representationController.documentId = id
					representationController.view = view

					applyObjectAccess()

					let viewIndex = documentDecorator.registeredViews.length
					let required = !isNew || representationController.requestRepresentationOnCreate
					if ((required || isLoading) && typeof view.showSkeleton === "function"){
						view.showSkeleton()
					}
					documentDecorator.registerView(view, representationController, required && !isLoading)
					if (!required && !isLoading){
						documentDecorator.releaseView(viewIndex)
					}
				}

				function addView(viewTypeId, view){
					views[viewTypeId] = view
					viewAdded(viewTypeId, view)
				}
			}
		}

		function createDocumentData(id, typeId, isNew){
			if (root.getDocumentIndexByDocumentId(id) >= 0){
				return
			}

			let documentData = documentDataFactory.createObject(root)
			documentData.id = id
			documentData.typeId = typeId

			if (id in root.__internal.cachedDocumentNames){
				documentData.name = root.__internal.cachedDocumentNames[id]
				delete root.__internal.cachedDocumentNames[id]
			}

			if (id in root.__internal.cachedDocumentObjectIds){
				documentData.objectId = root.__internal.cachedDocumentObjectIds[id]
				delete root.__internal.cachedDocumentObjectIds[id]
			}

			if (!isNew){
				isNew = false
			}
			documentData.isNew = isNew

			openedDocuments.push(documentData)
		}

		function removeDocumentData(documentId){
			let index = root.getDocumentIndexByDocumentId(documentId)
			if (index < 0){
				return
			}

			delete pendingDataLoaded[documentId]
			delete readyEmitted[documentId]
			delete cachedDocumentObjectIds[documentId]
			delete readOnlyDocumentIds[documentId]
			delete documentSaveNameResolvers[documentId]
			let documentData = openedDocuments[index]
			openedDocuments.splice(index, 1)
			documentData.destroy()
		}

		// Emits root.documentReady() at most once per document, when the document
		// has finished loading, has a view and its representation is received.
		// Safe to call from multiple code paths.
		function maybeEmitDocumentReady(documentId){
			let index = root.getDocumentIndexByDocumentId(documentId)
			if (index < 0){
				return
			}

			if (readyEmitted[documentId]){
				return
			}

			let docData = openedDocuments[index]
			if (docData.isLoading){
				return
			}

			let viewTypeIds = Object.keys(docData.views)
			if (viewTypeIds.length === 0){
				return
			}

			let decorator = docData.documentDecorator
			if (decorator.isUpdatingRepresentation() || decorator.hasFailedRepresentation()){
				return
			}

			if (!docData.representationReceived && decorator.isAwaitingRepresentation(docData.isNew)){
				return
			}

			readyEmitted[documentId] = true

			let controllers = decorator.registeredRepresentation
			let representationController = controllers.length > 0 ? controllers[0] : null
			root.documentReady(documentId, docData.typeId, docData.isNew, representationController)
		}
	}
}
