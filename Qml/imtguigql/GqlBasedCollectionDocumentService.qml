import QtQuick 2.12
import Acf 1.0
import imtdocgui 1.0
import imtbaseCollectionDocumentServiceSdl 1.0
import imtbaseUndoManagerSdl 1.0
import Qt.labs.settings 1.0

DocumentServiceBase {
	id: root

	property var permissionPaths: ({})
	property string collectionId

	// Refused and not sent again: the page would wait for the answer forever
	readonly property string __sessionRefusedMessage: qsTr("The server refused the request: the session of this page is no longer valid.")

	property CollectionId collectionIdObj: CollectionId{
		m_collectionId: root.collectionId
	}

	property SubscriptionClient documentManagerSubscription: SubscriptionClient{
		autoSubscribe: false
		sdlInputObject: root.collectionIdObj

		function getHeaders(){
			return root.getHeaders()
		}

		onMessageReceived: {
			let objectId = data.getData("objectId")
			let documentId = data.getData("documentId")
			let documentName = data.getData("documentName")
			let objectTypeId = data.getData("objectTypeId")
			let hasNameProvider = data.getData("hasNameProvider")
			let isDirty = data.getData("isDirty")
			let operation = data.getData("documentOperation")

			if (objectId !== undefined && objectId !== ""){
				root.setDocumentObjectId(documentId, objectId)
			}

			if (operation === "DocumentOpened"){
				root.reflectRemoteDocumentOpened(documentId, objectId, objectTypeId, documentName, hasNameProvider, isDirty)
			}
			else if (operation === "NewDocumentCreated"){
				root.reflectRemoteDocumentCreated(documentId, objectId, objectTypeId, documentName, hasNameProvider, isDirty)
			}
			else if (operation === "DocumentDataLoaded"){
				root.setDocumentIsLoading(documentId, false)
			}
			else if (operation === "DocumentClosed"){
				root.documentClosed(documentId)
			}
			else if (operation === "DocumentRenamed"){
				root.setDocumentName(documentId, documentName)
			}
			else if (operation === "DocumentSaved" && documentName !== ""){
				// The name follows the saved data, also when the server or another user saved the document
				root.setDocumentName(documentId, documentName)
			}

			// The source of a change is the request that made it, see GqlSdlRequestSender.send()
			let sourceId = data.containsKey("requestId") ? String(data.getData("requestId")) : ""

			root.documentManagerChanged(operation, objectId, documentId, documentName, sourceId, root.__getChangeIds(data))
		}

		onRefreshRequired: {
			root.synchronizeDocuments()
		}

		onIsRegisteredChanged: {
			if (root.documentManagerSubscription.isRegistered && root.__hasLoadingDocument()){
				root.__requestOpenedDocumentList()
			}
		}
	}

	property SubscriptionClient undoManagerSubscription: SubscriptionClient {
		autoSubscribe: false
		sdlInputObject: root.collectionIdObj

		function getHeaders(){
			return root.getHeaders()
		}

		onMessageReceived: {
			let documentId = data.getData("documentId")
			let availableUndoSteps = data.getData("availableUndoSteps")
			let availableRedoSteps = data.getData("availableRedoSteps")
			let isDirty = data.getData("isDirty")

			root.undoInfoReceived(documentId, availableUndoSteps, availableRedoSteps, isDirty)
		}
	}

	onCollectionIdChanged: {
		if (collectionId !== ""){
			root.collectionIdObj.m_collectionId = root.collectionId
			documentManagerSubscription.gqlCommandId = "On" + "DocumentManagerChanged"
			undoManagerSubscription.gqlCommandId = "On" + "UndoRedoChanged"
			documentManagerSubscription.registerSubscription()
			undoManagerSubscription.registerSubscription()
			root.__loadPendingCloses()
			root.__restoreOpenedDocuments()
			root.__retryServerCloses()
		}
	}

	// Stops the notifications of this service. Its owner calls it on destruction: on the web the service can outlive
	// the owner (it is destroyed only when no reference is left), and a live subscription would keep acting on events.
	function release(){
		documentManagerSubscription.unRegisterSubscription()
		undoManagerSubscription.unRegisterSubscription()
	}

	Component.onDestruction: {
		root.release()
	}

	onDocumentServiceActivated: {
		root.__restoreOpenedDocuments()
	}

	// Only a view restores the listed documents: asked once both the collection and a view are set, whichever comes last
	function __restoreOpenedDocuments(){
		if (root.collectionId !== "" && root.getDocumentServiceActiveView() !== null){
			root.getOpenedDocumentList()
		}
	}

	function getHeaders(){
		return {}
	}

	// The changeIds of a notification as strings, empty when the server does not tell what changed.
	// Copied at once: the next message overwrites the notification model.
	function __getChangeIds(notification){
		let changeIds = []
		let changeIdsModel = notification.containsKey("changeIds") ? notification.getData("changeIds") : null
		if (changeIdsModel && changeIdsModel.getItemsCount){
			for (let i = 0; i < changeIdsModel.getItemsCount(); ++i){
				changeIds.push(String(changeIdsModel.getData("", i)))
			}
		}

		return changeIds
	}

	// Catches up after a reconnect; the undo info tells which documents the server still has.
	function synchronizeDocuments(){
		root.__retryServerCloses()

		let documentIds = getOpenedDocumentIds()
		for (let i = 0; i < documentIds.length; ++i){
			root.__resyncDocumentIds[documentIds[i]] = true
			getUndoInfo(documentIds[i])
		}

		root.__requestOpenedDocumentList()
	}

	// The acknowledgements of the document subscription counted when the pending opened document list was asked for,
	// -1 while none is pending.
	property int __openedDocumentListRegistrationCount: -1

	// One acknowledgement both resumes the subscription and marks it stale: a list asked for since then is not asked again.
	function __requestOpenedDocumentList(){
		if (root.__openedDocumentListRegistrationCount === root.documentManagerSubscription.registrationCount){
			return
		}

		root.getOpenedDocumentList()
	}

	function getOpenedDocumentList(){
		startGetOpenedDocumentList()

		if (getOpenedDocumentListOverride){
			getOpenedDocumentListOverride()
			return
		}

		root.__openedDocumentListRegistrationCount = root.documentManagerSubscription.registrationCount
		collectionIdInput.m_collectionId = collectionId
		getOpenedDocumentListRequest.send(collectionIdInput)
	}

	function openDocument(typeId, documentId){
		let existingDocumentId = getDocumentIdByObjectId(documentId)
		if (existingDocumentId !== ""){
			documentAlreadyOpened(existingDocumentId, typeId)
			return
		}

		// One navigation can ask for the same object twice before the first answer arrives.
		if (root.__openingObjectIds[documentId] !== undefined){
			return
		}

		startOpenDocument(documentId, typeId)

		if (openDocumentOverride){
			openDocumentOverride(typeId, documentId)
			return
		}

		root.__openingObjectIds[documentId] = root.documentManagerSubscription.registrationCount

		// The server would hand out the document it is about to close: opened once the close is answered
		if (root.__closeIsPending(documentId)){
			root.__openAfterClose[documentId] = typeId
			if (!root.openAfterCloseTimer.running)
				root.openAfterCloseTimer.start()
			return
		}

		root.__sendOpenDocument(typeId, documentId)
	}

	function __sendOpenDocument(typeId, objectId){
		openDocumentRequest.typeId = typeId
		objectIdInput.m_id = objectId
		objectIdInput.m_collectionId = collectionId

		openDocumentRequest.send(objectIdInput)
	}

	// Creates a new document of the given typeId.
	//
	// Optional `proposedSourceDocumentId`: if non-empty, propagated to the
	// server in `DocumentTypeId.proposedSourceDocumentId` so that the new
	// collection object is inserted with this id (see
	// CCollectionDocumentServiceControllerComp::OnCreateNewDocument and
	// TCollectionDocumentServiceWrap::InsertNewObject). This lets the client
	// pre-allocate the object id (e.g. a fresh UUID) and keeps client- and
	// server-side representations consistent (`representation.m_id` matches
	// the persisted object id without an extra round-trip).
	function createDocument(typeId, proposedSourceDocumentId){
		startCreateDocument(typeId)

		if (createDocumentOverride){
			createDocumentOverride(typeId, proposedSourceDocumentId)
			return
		}

		documentTypeIdInput.m_typeId = typeId
		documentTypeIdInput.m_collectionId = collectionId
		documentTypeIdInput.m_proposedSourceDocumentId = proposedSourceDocumentId || ""
		createDocumentRequest.typeId = typeId
		createDocumentRequest.proposedObjectId = proposedSourceDocumentId || ""

		createDocumentRequest.send(documentTypeIdInput)
	}

	// Unified entry point for single- and multi-document workspaces:
	// - if objectId is empty, creates a new document of the given typeId
	//   (forwarding `proposedSourceDocumentId` to createDocument())
	// - otherwise opens the existing collection object identified by objectId
	// Existing per-document deduplication in openDocument() (via
	// getDocumentIdByObjectId) still applies, so calling this repeatedly for
	// the same objectId will surface documentAlreadyOpened.
	function openOrCreateByObjectId(typeId, objectId, proposedSourceDocumentId){
		if (!objectId || objectId === ""){
			createDocument(typeId, proposedSourceDocumentId)
		}
		else{
			openDocument(typeId, objectId)
		}
	}

	function saveDocument(documentId, documentName){
		startSaveDocument(documentId)

		let index = getDocumentIndexByDocumentId(documentId)
		let decorator = index >= 0 ? __internal.openedDocuments[index].documentDecorator : null
		if (decorator){
			decorator.saveAfterUpdates(function(){
				root.sendSaveDocument(documentId, documentName)
			})
		}
		else{
			sendSaveDocument(documentId, documentName)
		}
	}

	function sendSaveDocument(documentId, documentName){
		if (saveDocumentOverride){
			saveDocumentOverride(documentId, documentName)
			return
		}

		let resolvedDocumentName = root.resolveDocumentNameForSave(documentId, documentName || "")

		saveDocumentInput.m_documentId = documentId || ""
		saveDocumentInput.m_documentName = resolvedDocumentName
		saveDocumentInput.m_collectionId = collectionId || ""
		saveDocumentRequest.documentId = documentId || ""

		saveDocumentRequest.send(saveDocumentInput)
	}

	function closeDocument(documentId, force){
		let closeFunc = function(result){
			if (result === undefined){
				// Cancel
				closeDocumentCancelled(documentId)
				return
			}

			if (result){
				// Try save. Both handlers disconnect each other, so both are declared before either is defined.
				let savedFunc = null
				let savedFailedFunc = null

				savedFunc = function(savedDocumentId){
					if (documentId === savedDocumentId){
						documentSaved.disconnect(savedFunc)
						saveDocumentFailed.disconnect(savedFailedFunc)
						closeFunc(false)
					}
				}

				savedFailedFunc = function(savedDocumentId, message){
					if (documentId === savedDocumentId){
						documentSaved.disconnect(savedFunc)
						saveDocumentFailed.disconnect(savedFailedFunc)
						closeDocumentCancelled(documentId)
					}
				}

				if (!documentViewsAcceptSave(documentId)){
					closeDocumentCancelled(documentId)
					return
				}

				commitDocumentChanges(documentId)

				documentSaved.connect(savedFunc)
				saveDocumentFailed.connect(savedFailedFunc)
				saveDocument(documentId)
			}
			else{
				// Close
				startCloseDocument(documentId)

				if (closeDocumentOverride){
					closeDocumentOverride(documentId)
					return
				}

				// Nothing is left to lose: the tab goes at once, the server closes the document in the background
				root.__serverClosingDocuments[documentId] = getDocumentObjectId(documentId)
				root.__storePendingCloses()
				root.__closeQueue.push(documentId)
				documentClosed(documentId)
				root.__sendNextClose()
			}
		}

		if (!force && (root.documentHasPendingUpdates(documentId) || (root.documentIsDirty(documentId) && !root.documentIsUntouchedNew(documentId)))){
			tryCloseDirtyDocument(documentId, closeFunc)
		}
		else{
			closeFunc(false)
		}
	}

	// Closes waiting for the server, sent one at a time: the request object answers only the last one sent
	property var __closeQueue: []

	// Objects asked for while the server still closes their document: objectId -> typeId
	property var __openAfterClose: ({})

	function __sendNextClose(){
		if (root.closeDocumentRequest.documentId !== "" || root.__closeQueue.length === 0){
			return
		}

		let documentId = root.__closeQueue.shift()
		documentIdInput.m_id = documentId
		documentIdInput.m_collectionId = collectionId
		closeDocumentRequest.documentId = documentId

		closeDocumentRequest.send(documentIdInput)
	}

	// closed: the server answered; otherwise the close is sent again after a reconnect
	function __finishServerClose(documentId, closed){
		let objectId = root.__serverClosingDocuments[documentId]
		if (closed){
			delete root.__serverClosingDocuments[documentId]
			root.__storePendingCloses()
		}

		closeDocumentRequest.documentId = ""

		if (objectId !== undefined && root.__openAfterClose[objectId] !== undefined){
			let typeId = root.__openAfterClose[objectId]
			delete root.__openAfterClose[objectId]
			root.__sendOpenDocument(typeId, objectId)
		}

		// Not sent from inside the answer of the same request object
		Qt.callLater(root.__sendNextClose)
	}

	// A close that failed is not waited for: it is sent again after a reconnect
	function __closeIsPending(objectId){
		let inFlightId = closeDocumentRequest.documentId
		if (inFlightId !== "" && root.__serverClosingDocuments[inFlightId] === objectId){
			return true
		}

		for (let i = 0; i < root.__closeQueue.length; ++i){
			if (root.__serverClosingDocuments[root.__closeQueue[i]] === objectId){
				return true
			}
		}

		return false
	}

	// A close the server does not answer does not keep the object from opening: the server then hands out the open document
	property Timer openAfterCloseTimer: Timer {
		interval: 10000
		onTriggered: {
			let objectIds = Object.keys(root.__openAfterClose)
			for (let i = 0; i < objectIds.length; ++i){
				let typeId = root.__openAfterClose[objectIds[i]]
				delete root.__openAfterClose[objectIds[i]]
				root.__sendOpenDocument(typeId, objectIds[i])
			}
		}
	}

	// The document is open again, e.g. the server handed it out once more: it is not closed later
	function __forgetServerClose(documentId){
		delete root.__serverClosingDocuments[documentId]
		root.__storePendingCloses()
		let index = root.__closeQueue.indexOf(documentId)
		if (index >= 0){
			root.__closeQueue.splice(index, 1)
		}
	}

	// The closes the server has not confirmed outlive a reload of the page: else the server workspace would bring the tab back
	property Settings __pendingCloseStorage: Settings {
		category: "DocumentService"
	}

	function __pendingClosesKey(){
		return "PendingCloses_" + root.collectionId
	}

	function __storePendingCloses(){
		if (root.collectionId === ""){
			return
		}

		let text = Object.keys(root.__serverClosingDocuments).length > 0 ? JSON.stringify(root.__serverClosingDocuments) : ""
		root.__pendingCloseStorage.setValue(root.__pendingClosesKey(), text)
	}

	function __loadPendingCloses(){
		let text = String(root.__pendingCloseStorage.value(root.__pendingClosesKey(), "") || "")
		if (text === ""){
			return
		}

		let stored = {}
		try {
			stored = JSON.parse(text)
		}
		catch (error){
			console.warn("Pending document closes could not be read:", error.message)
		}

		for (let documentId in stored){
			if (root.__serverClosingDocuments[documentId] === undefined){
				root.__serverClosingDocuments[documentId] = stored[documentId]
			}
		}
	}

	function __retryServerCloses(){
		for (let documentId in root.__serverClosingDocuments){
			if (documentId !== closeDocumentRequest.documentId && root.__closeQueue.indexOf(documentId) < 0){
				root.__closeQueue.push(documentId)
			}
		}

		root.__sendNextClose()
	}

	function doUndo(documentId, steps){
		startUndo(documentId, steps)

		if (doUndoOverride){
			doUndoOverride(documentId, steps)
			return
		}

		undoRedoInput.m_documentId = documentId
		undoRedoInput.m_steps = steps
		collectionUndoRedoInput.m_collectionId = collectionId
		collectionUndoRedoInput.m_undoRedoInput = undoRedoInput
		doUndoRequest.documentId = documentId

		doUndoRequest.send(collectionUndoRedoInput)
	}

	function doRedo(documentId, steps){
		startRedo(documentId, steps)

		if (doRedoOverride){
			doRedoOverride(documentId, steps)
			return
		}

		undoRedoInput.m_documentId = documentId
		undoRedoInput.m_steps = steps
		collectionUndoRedoInput.m_collectionId = collectionId
		collectionUndoRedoInput.m_undoRedoInput = undoRedoInput
		doRedoRequest.documentId = documentId

		doRedoRequest.send(collectionUndoRedoInput)
	}

	function resetUndo(documentId){
		startResetUndo(documentId)
	}

	function getUndoInfo(documentId){
		startUndoInfoReceive(documentId)

		if (getUndoInfoOverride){
			getUndoInfoOverride(documentId)
			return
		}

		documentIdInput.m_id = documentId
		documentIdInput.m_collectionId = collectionId

		getUndoInfoRequest.send(documentIdInput)
	}

	property CollectionId collectionIdInput: CollectionId {}
	property ObjectId objectIdInput: ObjectId {}
	property DocumentId documentIdInput: DocumentId {}
	property SaveDocumentInput saveDocumentInput: SaveDocumentInput {}
	property DocumentTypeId documentTypeIdInput: DocumentTypeId {}
	property CollectionUndoRedoInput collectionUndoRedoInput: CollectionUndoRedoInput {}
	property UndoRedoInput undoRedoInput: UndoRedoInput {}

	property GqlSdlRequestSender getOpenedDocumentListRequest: GqlSdlRequestSender {
		permissionPath: root.permissionPaths[gqlCommandId] || ""
		gqlCommandId: ImtbaseCollectionDocumentServiceSdlCommandIds.s_getOpenedDocumentList
		sdlObjectComp: Component {
			DocumentList {
				onFinished: {
					root.__openedDocumentListRegistrationCount = -1
					root.__applyLoadingStates(m_documentList)
					root.openedDocumentListReceived(m_documentList)
					root.__continueLoadingResync()
				}
			}
		}

		function getHeaders(){
			return root.getHeaders()
		}

		// The workspace covers itself while the list loads; without this a failed request left it covered.
		function onError(message, type){
			root.__openedDocumentListRegistrationCount = -1
			root.openedDocumentListReceiveFailed(message)
			root.__continueLoadingResync()
		}
	}

	// A DocumentDataLoaded lost on the way (e.g. a relay subscription refused with an expired token) must not keep
	// the document loading forever: the opened document list tells the state, asked again while the server still loads.
	property int __loadingResyncAttemptsLeft: 0

	// A DocumentDataLoaded sent while the subscription is not acknowledged is lost, e.g. right after a switch to another
	// organization, when every subscription starts again: the opened document list is asked as soon as the messages arrive.
	// registrationCountAtOpen: the acknowledgements counted when the document was asked for.
	function __syncLoadingAfterOpen(registrationCountAtOpen){
		if (!root.documentManagerSubscription.isRegistered){
			return
		}

		if (root.documentManagerSubscription.registrationCount !== registrationCountAtOpen && root.__hasLoadingDocument()){
			root.getOpenedDocumentList()
		}
	}

	// Every editor of the service learns that a missed DocumentDataLoaded happened, not only the collection hosts.
	// The read-only state is recorded before the hosts restore the listed documents.
	function __applyLoadingStates(documentInfoList){
		for (let i = 0; i < documentInfoList.count; ++i){
			let documentInfo = documentInfoList.get(i).item
			let documentId = String(documentInfo.m_documentId)
			if (documentInfo.m_isReadOnly === true){
				let wasReadOnly = root.documentIsReadOnly(documentId)
				root.__internal.readOnlyDocumentIds[documentId] = true
				if (!wasReadOnly)
					root.documentIsReadOnlyChanged(documentId)
			}
			if (root.documentIsOpened(documentId) && documentInfo.m_isLoading === false){
				root.setDocumentIsLoading(documentId, false)
			}
		}
	}

	function __startLoadingResync(){
		root.__loadingResyncAttemptsLeft = 6
		root.loadingResyncTimer.restart()
	}

	function __continueLoadingResync(){
		if (root.__loadingResyncAttemptsLeft > 0 && root.__hasLoadingDocument())
			root.loadingResyncTimer.restart()
	}

	function __hasLoadingDocument(){
		let documentIds = root.getOpenedDocumentIds()
		for (let i = 0; i < documentIds.length; ++i){
			if (root.documentIsLoading(documentIds[i]))
				return true
		}

		return false
	}

	property Timer loadingResyncTimer: Timer {
		interval: 5000
		onTriggered: {
			if (root.__loadingResyncAttemptsLeft > 0 && root.__hasLoadingDocument()){
				root.__loadingResyncAttemptsLeft = root.__loadingResyncAttemptsLeft - 1
				root.getOpenedDocumentList()
			}
		}
	}

	property GqlSdlRequestSender openDocumentRequest: GqlSdlRequestSender {
		permissionPath: root.permissionPaths[gqlCommandId] || ""
		gqlCommandId: ImtbaseCollectionDocumentServiceSdlCommandIds.s_openDocument
		releasePreviousResponse: true
		requestType: 1
		sdlObjectComp: Component {
			DocumentInfo {
				onFinished: {
					let registrationCountAtOpen = root.__openingObjectIds[m_objectId]
					delete root.__openingObjectIds[m_objectId]
					root.__forgetServerClose(String(m_documentId))
					root.handleDocumentOpened(m_documentId, m_objectId, m_objectTypeId, m_documentName, m_hasNameProvider, m_isDirty, m_isLoading === false, m_isReadOnly === true)
					if (root.documentIsLoading(m_documentId)){
						root.__startLoadingResync()
						root.__syncLoadingAfterOpen(registrationCountAtOpen)
					}
				}
			}
		}

		property string typeId

		function getHeaders(){
			return root.getHeaders()
		}

		function onError(message, type){
			root.__openingObjectIds = ({})
			root.openDocumentFailed("", message)
		}

		function onAuthorizationLost(){
			root.openDocumentRequest.onError(root.__sessionRefusedMessage, "")
			root.openDocumentRequest.finished(-1)
		}
	}

	// Object ids whose OpenDocument request has been sent and not answered yet, with the acknowledgements of the document
	// subscription counted when it was sent.
	property var __openingObjectIds: ({})

	// Documents whose representation is re-read once the server confirms it still has them.
	property var __resyncDocumentIds: ({})

	property GqlSdlRequestSender createDocumentRequest: GqlSdlRequestSender {
		permissionPath: root.permissionPaths[gqlCommandId] || ""
		gqlCommandId: ImtbaseCollectionDocumentServiceSdlCommandIds.s_createNewDocument
		releasePreviousResponse: true
		requestType: 1
		sdlObjectComp: Component {
			DocumentInfo {
				onFinished: {
					root.handleDocumentCreated(m_documentId, m_objectTypeId, m_documentName, m_hasNameProvider, root.createDocumentRequest.proposedObjectId, m_isDirty, true)
				}
			}
		}

		property string typeId
		property string proposedObjectId: ""

		function getHeaders(){
			return root.getHeaders()
		}

		function onError(message, type){
			root.createDocumentFailed(root.createDocumentRequest.typeId, message)
		}

		function onAuthorizationLost(){
			root.createDocumentRequest.onError(root.__sessionRefusedMessage, "")
			root.createDocumentRequest.finished(-1)
		}
	}

	property GqlSdlRequestSender saveDocumentRequest: GqlSdlRequestSender {
		permissionPath: root.permissionPaths[gqlCommandId] || ""
		gqlCommandId: ImtbaseCollectionDocumentServiceSdlCommandIds.s_saveDocument
		releasePreviousResponse: true
		requestType: 1
		sdlObjectComp: Component {
			DocumentOperationStatus {
				onFinished: {
					root.handleSaveDocumentResult(root.saveDocumentRequest.documentId, m_status, m_message, m_documentName)
				}
			}
		}

		property string documentId

		function getHeaders(){
			return root.getHeaders()
		}

		function onError(message, type){
			root.saveDocumentFailed(root.saveDocumentRequest.documentId, message)
		}

		function onAuthorizationLost(){
			root.saveDocumentRequest.onError(root.__sessionRefusedMessage, "")
			root.saveDocumentRequest.finished(-1)
		}
	}

	property GqlSdlRequestSender closeDocumentRequest: GqlSdlRequestSender {
		permissionPath: root.permissionPaths[gqlCommandId] || ""
		gqlCommandId: ImtbaseCollectionDocumentServiceSdlCommandIds.s_closeDocument
		releasePreviousResponse: true
		requestType: 1
		sdlObjectComp: Component {
			DocumentOperationStatus {
				onFinished: {
					// Any answer ends the close: the tab is gone, InvalidDocumentId means the server has no such document
					root.__finishServerClose(root.closeDocumentRequest.documentId, true)
				}
			}
		}

		property string documentId: ""

		function getHeaders(){
			return root.getHeaders()
		}

		function onError(message, type){
			console.warn("CloseDocument failed, sent again after a reconnect:", root.closeDocumentRequest.documentId, message)
			root.__finishServerClose(root.closeDocumentRequest.documentId, false)
		}

		// Forbidden or a lost session end the request without onError()
		onFinished: {
			if (status < 0 && root.closeDocumentRequest.documentId !== ""){
				root.__finishServerClose(root.closeDocumentRequest.documentId, false)
			}
		}
	}

	property GqlSdlRequestSender doUndoRequest: GqlSdlRequestSender {
		permissionPath: root.permissionPaths[gqlCommandId] || ""
		gqlCommandId: ImtbaseCollectionDocumentServiceSdlCommandIds.s_doUndo
		releasePreviousResponse: true
		requestType: 1

		sdlObjectComp: Component {
			UndoStatus {
				onFinished: {
					root.handleUndoResult(root.doUndoRequest.documentId, m_status)
				}
			}
		}

		property string documentId

		function getHeaders(){
			return root.getHeaders()
		}

		function onError(message, type){
			root.undoFailed(documentId, message)
		}

		function onAuthorizationLost(){
			root.doUndoRequest.onError(root.__sessionRefusedMessage, "")
			root.doUndoRequest.finished(-1)
		}
	}

	property GqlSdlRequestSender doRedoRequest: GqlSdlRequestSender {
		permissionPath: root.permissionPaths[gqlCommandId] || ""
		gqlCommandId: ImtbaseCollectionDocumentServiceSdlCommandIds.s_doRedo
		releasePreviousResponse: true
		requestType: 1

		sdlObjectComp: Component {
			UndoStatus {
				onFinished: {
					root.handleRedoResult(root.doRedoRequest.documentId, m_status)
				}
			}
		}

		property string documentId

		function getHeaders(){
			return root.getHeaders()
		}

		function onError(message, type){
			root.redoFailed(documentId, message)
		}

		function onAuthorizationLost(){
			root.doRedoRequest.onError(root.__sessionRefusedMessage, "")
			root.doRedoRequest.finished(-1)
		}
	}

	property GqlSdlRequestSender getUndoInfoRequest: GqlSdlRequestSender {
		permissionPath: root.permissionPaths[gqlCommandId] || ""
		gqlCommandId: ImtbaseCollectionDocumentServiceSdlCommandIds.s_getUndoInfo
		releasePreviousResponse: true
		sdlObjectComp: Component {
			UndoInfo {
				onFinished: {
					let documentId = String(m_documentId)
					let resync = root.__resyncDocumentIds[documentId] === true
					delete root.__resyncDocumentIds[documentId]

					if (m_status && String(m_status.m_status) === "InvalidDocumentId"){
						root.handleDocumentLost(documentId)
						return
					}

					root.undoInfoReceived(documentId, m_availableUndoSteps, m_availableRedoSteps, m_isDirty)

					if (resync){
						root.updateDocumentRepresentation(documentId)
					}
				}
			}
		}

		function getHeaders(){
			return root.getHeaders()
		}
	}
}
