import QtQuick 2.12
import QtTest 1.12
import imtgui 1.0
import imtdocgui 1.0
import imtguigql 1.0
import imtcolgui 1.0
import imtqmltest 1.0

TestCase {
	id: testCase

	name: "SingleDocumentCollectionView"
	when: windowShown

	property string typeId: "TestType"
	property string viewTypeId: "TestView"

	Component {
		id: serviceComp

		GqlBasedCollectionDocumentService {
			closeDocumentOverride: function(documentId){
				handleCloseDocumentResult(documentId, "Success")
			}
		}
	}

	Component {
		id: workspaceComp

		SingleDocumentCollectionView {
			width: 400
			height: 300
		}
	}

	Component {
		id: collectionComp

		CollectionView {
		}
	}

	Component {
		id: viewComp

		ViewBase {
			width: 10
			height: 10
		}
	}

	Component {
		id: controllerComp

		DocumentRepresentationController {
			representationModel: QtObject {
				signal modelChanged(var changeSet)
			}

			function updateRepresentationFromDocument(){
				startUpdateRepresentation(documentId, representationModel)
				representationUpdated(documentId, representationModel)
			}

			function updateDocumentFromRepresentation(){
			}
		}
	}

	function init(){
		GqlTestTransport.reset()
	}

	function createWorkspace(){
		let service = createTemporaryObject(serviceComp, testCase)
		service.registerDocumentViewData(typeId, viewTypeId, viewComp, controllerComp)

		// TestCase itself is invisible, the workspace needs a visible parent
		let workspace = createTemporaryObject(workspaceComp, testCase.parent, {"documentManager": service})
		workspace.setCollectionViewComp("Collection", collectionComp)

		return {"service": service, "workspace": workspace}
	}

	// Loading overlays are the items with start/stop and a caption
	function visibleLoadingCount(item){
		let count = 0
		if (item.start !== undefined && item.stop !== undefined && item.captionVisible !== undefined && item.visible){
			count++
		}

		for (let i = 0; i < item.children.length; ++i){
			count += visibleLoadingCount(item.children[i])
		}

		return count
	}

	function documentInfo(documentId, isLoading){
		return {"documentId": documentId, "documentName": documentId, "objectTypeId": typeId, "objectId": "obj-" + documentId,
			"isDirty": false, "hasNameProvider": false, "isLoading": isLoading}
	}

	function receiveDocumentList(context, documents){
		GqlTestTransport.queueResponse("GetOpenedDocumentList", JSON.stringify({"data": {"GetOpenedDocumentList": {"documentList": documents}}}))
		let requestsBefore = GqlTestTransport.requestCount

		context.service.getOpenedDocumentList()

		tryVerify(function(){ return GqlTestTransport.requestCount > requestsBefore }, 5000)
		// the reply is delivered on the next event loop turns
		wait(100)
	}

	function findNavigableItem(item){
		if (item.processSegment !== undefined && item.segmentIsSupported(typeId)){
			return item
		}

		for (let i = 0; i < item.children.length; ++i){
			let found = findNavigableItem(item.children[i])
			if (found){
				return found
			}
		}

		return null
	}

	// The sender of the path knows the access only, not that the document is a system one: the mark of the list stays
	function test_navigationKeepsTheMarkOfASystemDocument(){
		let context = createWorkspace()
		context.service.openDocumentOverride = function(objectTypeId, objectId){}
		// The view takes the paths when a type is registered, createWorkspace() registers it before the view exists
		context.service.documentViewRegistered(typeId, viewTypeId)

		let navigableItem = null
		tryVerify(function(){
			navigableItem = findNavigableItem(context.workspace)
			return navigableItem !== null
		}, 3000, "The view takes the paths of the document type")
		context.service.setObjectReadOnly("systemObj", true, true)

		navigableItem.activated({"readOnly": true}, ["systemObj"], typeId)
		navigableItem.activated({"readOnly": true}, ["sharedObj"], typeId)
		navigableItem.activated({"readOnly": true, "isSystem": true}, ["otherSystemObj"], typeId)

		verify(context.service.isObjectSystem("systemObj"))
		verify(context.service.isObjectReadOnly("sharedObj"))
		verify(!context.service.isObjectSystem("sharedObj"))
		verify(context.service.isObjectSystem("otherSystemObj"))
	}

	// A DocumentDataLoaded lost while resubscribing, e.g. on a tenant switch, must not leave the overlay on
	function test_listCompletesMissedDataLoading(){
		let context = createWorkspace()
		context.service.handleDocumentOpened("doc", "obj-doc", typeId, "doc", false, false)
		verify(context.service.documentIsLoading("doc"), "Loading until DocumentDataLoaded")
		tryVerify(function(){ return visibleLoadingCount(context.workspace) > 0 }, 3000, "The overlay is shown")

		receiveDocumentList(context, [documentInfo("doc", false)])

		verify(!context.service.documentIsLoading("doc"), "The server says it is loaded")
		compare(visibleLoadingCount(context.workspace), 0, "No overlay stays")
		compare(GqlTestTransport.requestedCommands().filter(function(command){ return command === "GetOpenedDocumentList" }).length, 1)
	}

	function test_listKeepsDocumentLoadingOnTheServerLoading(){
		let context = createWorkspace()
		context.service.handleDocumentOpened("doc", "obj-doc", typeId, "doc", false, false)

		receiveDocumentList(context, [documentInfo("doc", true)])

		verify(context.service.documentIsLoading("doc"))
		verify(visibleLoadingCount(context.workspace) > 0)
	}

	function openAnswer(isLoading){
		return JSON.stringify({"data": {"OpenDocument": {"documentId": "doc", "documentName": "doc", "hasNameProvider": false,
			"isDirty": false, "isLoading": isLoading, "objectId": "obj-doc", "objectTypeId": typeId}}})
	}

	function listRequestCount(){
		return GqlTestTransport.requestedCommands().filter(function(command){ return command === "GetOpenedDocumentList" }).length
	}

	function openFromServer(context, isLoading){
		GqlTestTransport.queueResponse("OpenDocument", openAnswer(isLoading))
		context.service.openDocument(typeId, "obj-doc")
		tryVerify(function(){ return context.service.documentIsOpened("doc") }, 5000, "The document is opened")
		wait(100)
	}

	// The server already has the data: nothing waits for a DocumentDataLoaded that may never come
	function test_openAnswerWithLoadedDataEndsLoading(){
		let context = createWorkspace()

		openFromServer(context, false)

		verify(!context.service.documentIsLoading("doc"))
		compare(visibleLoadingCount(context.workspace), 0)
		verify(!context.service.loadingResyncTimer.running, "No resync is planned")
	}

	// A DocumentDataLoaded lost on the way, e.g. a relay subscription refused with an expired token
	function test_lostDataLoadedIsResyncedOnce(){
		let context = createWorkspace()
		context.service.loadingResyncTimer.interval = 200
		let listsBefore = listRequestCount()

		openFromServer(context, true)
		verify(context.service.documentIsLoading("doc"), "The server is still loading")

		GqlTestTransport.queueResponse("GetOpenedDocumentList", JSON.stringify({"data": {"GetOpenedDocumentList": {"documentList": [documentInfo("doc", false)]}}}))
		tryVerify(function(){ return !context.service.documentIsLoading("doc") }, 3000, "The opened document list ends the loading")
		compare(visibleLoadingCount(context.workspace), 0)

		wait(500)
		compare(listRequestCount() - listsBefore, 1, "One request")
	}

	// Opening an organization switches to it and every subscription starts again: a DocumentDataLoaded sent before the
	// server acknowledged the subscription is lost, the list is asked as soon as it is acknowledged (ImagingTools/ProLife#170)
	function test_lostDataLoadedIsSyncedOnRegistration(){
		let context = createWorkspace()
		let subscription = context.service.documentManagerSubscription
		subscription.isRegistered = false
		let listsBefore = listRequestCount()

		openFromServer(context, true)
		wait(300)
		compare(listRequestCount() - listsBefore, 0, "Nothing to ask before the subscription is acknowledged")

		GqlTestTransport.queueResponse("GetOpenedDocumentList", listAnswer(false))
		subscription.registrationCount = subscription.registrationCount + 1
		subscription.isRegistered = true

		tryVerify(function(){ return !context.service.documentIsLoading("doc") }, 1000, "Asked at the acknowledgement, not after the interval")
		compare(listRequestCount() - listsBefore, 1, "One request")
	}

	// Acknowledged while the document was opened: the message may have been sent before, the list is asked at once
	function test_registrationDuringOpenSyncsAtOnce(){
		let context = createWorkspace()
		let subscription = context.service.documentManagerSubscription
		subscription.isRegistered = true
		let listsBefore = listRequestCount()

		GqlTestTransport.queueResponse("OpenDocument", openAnswer(true))
		GqlTestTransport.queueResponse("GetOpenedDocumentList", listAnswer(false))
		context.service.openDocument(typeId, "obj-doc")
		subscription.registrationCount = subscription.registrationCount + 1

		tryVerify(function(){ return context.service.documentIsOpened("doc") && !context.service.documentIsLoading("doc") }, 1000, "Asked at once")
		compare(listRequestCount() - listsBefore, 1, "One request")
	}

	// Two documents opened one after the other with an acknowledgement in between: the first one was asked for before
	// it, its message may be lost, so its answer asks for the list although the second one was sent after it
	function test_acknowledgementBetweenTwoOpeningsSyncsTheFirst(){
		let context = createWorkspace()
		let subscription = context.service.documentManagerSubscription
		subscription.isRegistered = true
		let listsBefore = listRequestCount()

		GqlTestTransport.queueResponse("OpenDocument", JSON.stringify({"data": {"OpenDocument": {"documentId": "a", "documentName": "a", "hasNameProvider": false,
			"isDirty": false, "isLoading": true, "objectId": "obj-a", "objectTypeId": typeId}}}))
		GqlTestTransport.queueResponse("OpenDocument", JSON.stringify({"data": {"OpenDocument": {"documentId": "b", "documentName": "b", "hasNameProvider": false,
			"isDirty": false, "isLoading": true, "objectId": "obj-b", "objectTypeId": typeId}}}))
		GqlTestTransport.queueResponse("GetOpenedDocumentList", JSON.stringify({"data": {"GetOpenedDocumentList": {"documentList": [documentInfo("a", false), documentInfo("b", true)]}}}))

		context.service.openDocument(typeId, "obj-a")
		subscription.registrationCount = subscription.registrationCount + 1
		context.service.openDocument(typeId, "obj-b")

		tryVerify(function(){ return listRequestCount() - listsBefore === 1 }, 1000, "The list is asked at the answer to the first opening")
		compare(listRequestCount() - listsBefore, 1, "One request")
	}

	// A resumed subscription is acknowledged and marked stale by one start_ack: the list is asked once
	function test_resumedSubscriptionAsksForTheListOnce(){
		let context = createWorkspace()
		let subscription = context.service.documentManagerSubscription
		subscription.isRegistered = false
		openFromServer(context, true)
		let listsBefore = listRequestCount()

		GqlTestTransport.queueResponse("GetOpenedDocumentList", listAnswer(false))
		subscription.registrationCount = subscription.registrationCount + 1
		subscription.isRegistered = true
		subscription.markStale()

		tryVerify(function(){ return !context.service.documentIsLoading("doc") }, 1000, "The list ends the loading")
		wait(300)
		compare(listRequestCount() - listsBefore, 1, "One request")
	}

	// A subscription acknowledged before the opening delivers the message: nothing is asked
	function test_registeredSubscriptionWaitsForTheMessage(){
		let context = createWorkspace()
		context.service.documentManagerSubscription.isRegistered = true
		let listsBefore = listRequestCount()

		openFromServer(context, true)
		wait(500)

		compare(listRequestCount() - listsBefore, 0)
		verify(context.service.documentIsLoading("doc"))
	}

	function test_dataLoadedInTimeSendsNoResync(){
		let context = createWorkspace()
		context.service.loadingResyncTimer.interval = 200
		let listsBefore = listRequestCount()

		openFromServer(context, true)
		context.service.setDocumentIsLoading("doc", false)
		wait(500)

		compare(listRequestCount(), listsBefore)
	}

	function listAnswer(isLoading){
		return JSON.stringify({"data": {"GetOpenedDocumentList": {"documentList": [documentInfo("doc", isLoading)]}}})
	}

	// The list may still say "loading": it is asked again until the server has the data
	function test_serverStillLoadingIsAskedAgain(){
		let context = createWorkspace()
		context.service.loadingResyncTimer.interval = 100
		let listsBefore = listRequestCount()

		// Queued before the open: the resync timer starts with it and may ask before openFromServer returns
		GqlTestTransport.queueResponse("GetOpenedDocumentList", listAnswer(true))
		GqlTestTransport.queueResponse("GetOpenedDocumentList", listAnswer(true))
		GqlTestTransport.queueResponse("GetOpenedDocumentList", listAnswer(false))
		openFromServer(context, true)

		tryVerify(function(){ return !context.service.documentIsLoading("doc") }, 5000, "Loaded at the third answer")
		wait(500)
		compare(listRequestCount() - listsBefore, 3)
	}

	// A server that keeps loading is not asked forever
	function test_resyncAsksAFewTimesOnly(){
		let context = createWorkspace()
		context.service.loadingResyncTimer.interval = 50
		let listsBefore = listRequestCount()

		openFromServer(context, true)
		for (let i = 0; i < 10; ++i){
			GqlTestTransport.queueResponse("GetOpenedDocumentList", listAnswer(true))
		}

		wait(1500)
		compare(listRequestCount() - listsBefore, 6)
		verify(context.service.documentIsLoading("doc"))
	}

	// The messages the user is told
	Component {
		id: popupContainerComp

		PopupContainer {
			property var messages: []

			function addMessage(type, text, autoClose, id){
				messages.push([type, text])
			}
		}
	}

	function capturePopups(){
		let container = createTemporaryObject(popupContainerComp, testCase)
		let previous = PopupManager.popupContainer
		PopupManager.registerPopupContainer(container)

		return {"container": container, "previous": previous}
	}

	// A refused change is undone by reading the document again; without a message the edit just vanishes
	function test_refusedChangeIsTold(){
		let context = createWorkspace()
		let popups = capturePopups()
		context.service.handleDocumentOpened("doc", "obj-doc", typeId, "doc", false, false)

		context.service.updateDocumentFailed("doc", "Refused by the server")

		let errors = popups.container.messages.filter(function(message){ return message[0] === "error" })
		PopupManager.registerPopupContainer(popups.previous)
		compare(errors.length, 1)
		compare(errors[0][1], "Refused by the server")
	}
	function findHeader(item){
		if (item.getHeaderName !== undefined && item.setHeaderName !== undefined){
			return item
		}
		for (let i = 0; i < item.children.length; ++i){
			let found = findHeader(item.children[i])
			if (found){
				return found
			}
		}
		return null
	}

	// Watches the name and the unsaved mark of the document header until stopped
	function recordHeaderStates(header){
		let states = []
		let timer = Qt.createQmlObject("import QtQuick 2.12; Timer { interval: 5; repeat: true; running: true }", testCase)
		timer.triggered.connect(function(){
			let state = header.getHeaderName("doc") + (header.getHeaderDirty("doc") ? " (dirty)" : "")
			if (states.length === 0 || states[states.length - 1] !== state){
				states.push(state)
			}
		})
		return {"states": states, "timer": timer}
	}

	// A document saved with each change is dirty only during the save: the mark does not blink
	function test_dirtyForTheSaveOnlyDoesNotMarkTheName(){
		let context = createWorkspace()
		context.service.handleDocumentOpened("doc", "obj-doc", typeId, "Org", false, false)
		tryVerify(function(){ return findHeader(context.workspace).getHeaderName("doc") === "Org" }, 3000)
		let record = recordHeaderStates(findHeader(context.workspace))

		context.service.setDocumentIsDirty("doc", true)
		wait(30)
		context.service.setDocumentIsDirty("doc", false)
		wait(500)

		record.timer.destroy()
		compare(record.states.join(" | "), "Org")
	}

	// The mark is kept apart from the name, which stays as it is
	function test_unsavedChangesMarkTheName(){
		let context = createWorkspace()
		context.service.handleDocumentOpened("doc", "obj-doc", typeId, "Org", false, false)
		let header = findHeader(context.workspace)
		tryVerify(function(){ return header.getHeaderName("doc") === "Org" }, 3000)

		context.service.setDocumentIsDirty("doc", true)
		tryVerify(function(){ return header.getHeaderDirty("doc") }, 1000, "The mark comes once the change stays unsaved")
		compare(header.getHeaderName("doc"), "Org")

		context.service.setDocumentIsDirty("doc", false)
		verify(!header.getHeaderDirty("doc"), "Saved: the mark goes at once")
	}

	// The editor continuing the header (TenantEditor): records the calls, requestLeave answers with `leaveAnswer`
	// or, when it is null, keeps the callback until the test answers it
	Component {
		id: navigatorComp

		QtObject {
			property bool hasSubLevel: false
			property var leaveAnswer: true
			property var calls: []
			property var pendingLeave: null

			function canNavigateBack(){
				return hasSubLevel
			}

			function navigateBack(){
				calls.push("back")
			}

			function navigateToHeader(headerId){
				calls.push("header:" + headerId)
			}

			function requestLeave(callback){
				calls.push("leave")
				if (leaveAnswer === null){
					pendingLeave = callback
					return
				}
				callback(leaveAnswer)
			}
		}
	}

	// An open document with the section header of a navigator after it
	function openWithNavigator(){
		let context = createWorkspace()
		context.service.handleDocumentOpened("doc", "obj-doc", typeId, "Org", false, false)
		context.header = findHeader(context.workspace)
		tryVerify(function(){ return context.header.getHeaderName("doc") === "Org" }, 3000)

		context.navigator = createTemporaryObject(navigatorComp, testCase)
		context.workspace.subHeaderNavigator = context.navigator
		context.workspace.addDocumentSubHeader("section", "Members")

		return context
	}

	function test_subHeadersFollowTheDocument(){
		let context = openWithNavigator()
		context.workspace.addDocumentSubHeader("editor", "John")
		compare(context.header.getIndexById("section"), context.header.getIndexById("doc") + 1)
		compare(context.header.getIndexById("editor"), context.header.getIndexById("doc") + 2)

		context.workspace.removeDocumentSubHeader("section")
		compare(context.header.getIndexById("section"), -1)
		compare(context.header.getIndexById("editor"), -1, "The headers after it go too")
		verify(context.header.getIndexById("doc") >= 0)

		context.workspace.addDocumentSubHeader("section", "Members")
		context.service.closeDocument("doc")
		compare(context.header.getIndexById("section"), -1, "Closing the document takes its sub headers")
	}

	function test_subHeaderNeedsAnOpenDocument(){
		let context = createWorkspace()

		context.workspace.addDocumentSubHeader("section", "Members")

		compare(findHeader(context.workspace).getIndexById("section"), -1)
	}

	function test_backClosesTheSubLevelFirst(){
		let context = openWithNavigator()
		context.navigator.hasSubLevel = true

		context.header.closeClicked()

		compare(context.navigator.calls, ["back"])
		verify(context.service.documentIsOpened("doc"))
	}

	function test_backLeavesTheDocumentAtTheTopLevel(){
		let context = openWithNavigator()

		context.header.closeClicked()

		compare(context.navigator.calls, ["leave"])
		verify(!context.service.documentIsOpened("doc"))
	}

	function test_keptEditorKeepsTheDocument(){
		let context = openWithNavigator()
		context.navigator.leaveAnswer = false

		context.header.closeClicked()

		compare(context.navigator.calls, ["leave"])
		verify(context.service.documentIsOpened("doc"))
		compare(context.header.getIndexById("section"), context.header.getIndexById("doc") + 1)
	}

	function test_collectionHeaderLeavesTheDocument(){
		let context = openWithNavigator()

		context.header.headerItemClicked(0, "collection")

		compare(context.navigator.calls, ["leave"])
		verify(!context.service.documentIsOpened("doc"))
	}

	function test_headersFromTheDocumentOnGoToTheNavigator(){
		let context = openWithNavigator()
		context.workspace.addDocumentSubHeader("editor", "John")

		context.header.headerItemClicked(context.header.getIndexById("doc"), "doc")
		context.header.headerItemClicked(context.header.getIndexById("section"), "section")

		compare(context.navigator.calls, ["header:doc", "header:section"])
		verify(context.service.documentIsOpened("doc"))
	}

	// A second click while the editors are asked about does not start another close
	function test_noSecondLeaveWhileLeaving(){
		let context = openWithNavigator()
		context.navigator.leaveAnswer = null

		context.header.closeClicked()
		context.header.closeClicked()
		context.header.headerItemClicked(0, "collection")
		compare(context.navigator.calls, ["leave"])

		context.navigator.pendingLeave(false)
		context.header.closeClicked()
		compare(context.navigator.calls, ["leave", "leave"], "Answered: the header works again")
	}

	function test_withoutNavigatorBackClosesTheDocument(){
		let context = createWorkspace()
		context.service.handleDocumentOpened("doc", "obj-doc", typeId, "Org", false, false)
		let header = findHeader(context.workspace)
		tryVerify(function(){ return header.getHeaderName("doc") === "Org" }, 3000)

		header.closeClicked()

		verify(!context.service.documentIsOpened("doc"))
	}

	// Editors without a collection host (e.g. role, user editors) use the service directly
	function test_serviceAppliesTheListWithoutAView(){
		let service = createTemporaryObject(serviceComp, testCase)
		service.registerDocumentViewData(typeId, viewTypeId, viewComp, controllerComp)
		service.handleDocumentOpened("doc", "obj-doc", typeId, "doc", false, false)
		verify(service.documentIsLoading("doc"))

		receiveDocumentList({"service": service}, [documentInfo("doc", false)])

		verify(!service.documentIsLoading("doc"))
	}
}