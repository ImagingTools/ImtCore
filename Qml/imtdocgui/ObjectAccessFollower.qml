import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtguigql 1.0
import imtbaseImtCollectionSdl 1.0

// The access to a document may change while it is open: the document becomes read-only or editable,
// a document out of reach is closed
Item {
	id: objectAccessFollower

	property var collectionView: null
	property var documentManager: null
	property string collectionId: ""

	// Only the lists of documents which can be shared give the access of their rows
	property bool accessKnown: false

	// The open documents whose access may have changed and is not asked yet
	property var __pendingIds: []

	// The documents of the request under way: a newer request takes them over, after an error they wait again
	property var __requestedIds: []

	Connections {
		target: objectAccessFollower.collectionView
		ignoreUnknownSignals: true

		// The list may be hidden behind the document and read itself later
		function onCollectionOutdated(changeInfo){
			objectAccessFollower.noteChange(changeInfo)
		}
	}

	// The time until a failed request is repeated
	property int retryInterval: 30000

	Timer {
		id: retryTimer
		interval: objectAccessFollower.retryInterval
		onTriggered: {
			objectAccessFollower.requestAccess()
		}
	}

	Timer {
		id: requestTimer
		interval: 300
		onTriggered: {
			objectAccessFollower.requestAccess()
		}
	}

	function applyRow(elements, index){
		if (!objectAccessFollower.documentManager){
			return
		}

		objectAccessFollower.accessKnown = elements.containsKey("sharingAccess", index)
		let accessLevel = objectAccessFollower.accessKnown ? String(elements.getData("sharingAccess", index)) : ""
		let isSystem = elements.containsKey("isSystem", index) ? elements.getData("isSystem", index) === true : false
		objectAccessFollower.documentManager.setObjectReadOnly(elements.getData("id", index), accessLevel === "View", isSystem)
	}

	// A change that names its documents concerns only these, any other one may concern each open document
	function noteChange(changeInfo){
		if (!objectAccessFollower.documentManager || !objectAccessFollower.accessKnown){
			return
		}

		let changedIds = changeInfo && changeInfo.itemIds ? changeInfo.itemIds : []
		let pendingIds = objectAccessFollower.__pendingIds
		objectAccessFollower.__pendingIds = objectAccessFollower.documentManager.getOpenedObjectIds().filter(function(objectId){
			return changedIds.length === 0 || changedIds.indexOf(objectId) >= 0 || pendingIds.indexOf(objectId) >= 0
		})

		if (objectAccessFollower.__pendingIds.length > 0){
			requestTimer.start()
		}
	}

	function requestAccess(){
		let askedIds = objectAccessFollower.__pendingIds.concat(objectAccessFollower.__requestedIds)
		let objectIds = objectAccessFollower.documentManager ? objectAccessFollower.documentManager.getOpenedObjectIds().filter(function(objectId){
			return askedIds.indexOf(objectId) >= 0
		}) : []
		objectAccessFollower.__pendingIds = []
		objectAccessFollower.__requestedIds = objectIds
		retryTimer.stop()
		if (objectIds.length > 0){
			accessInput.m_objectIds = objectIds
			accessRequest.send(accessInput)
		}
	}

	function applyAccess(objectId, accessLevel, isSystem){
		if (accessLevel !== "None"){
			objectAccessFollower.documentManager.setObjectReadOnly(objectId, accessLevel === "View", isSystem)
			return
		}

		let hasUnsavedChanges = objectAccessFollower.documentManager.objectHasUnsavedChanges(objectId)
		let documentName = objectAccessFollower.documentManager.closeLostObject(objectId)
		if (documentName !== "" && hasUnsavedChanges){
			PopupManager.addWarningMessage(qsTr("The document \"%1\" is no longer available to you and was closed. The changes you had not saved are lost.").arg(documentName), false)
		}
		else if (documentName !== ""){
			PopupManager.addInfoMessage(qsTr("The document \"%1\" is no longer available to you and was closed").arg(documentName), true)
		}
	}

	GetDocumentAccessInput {
		id: accessInput
		m_collectionId: objectAccessFollower.collectionId
	}

	GqlSdlRequestSender {
		id: accessRequest
		gqlCommandId: ImtbaseImtCollectionSdlCommandIds.s_getDocumentAccess
		// An older answer would close a document that is available again
		dropOutdatedResponses: true

		sdlObjectComp: Component {
			GetDocumentAccessPayload {
				onFinished: {
					objectAccessFollower.__requestedIds = []
					for (let i = 0; m_items && i < m_items.count; ++i){
						let item = m_items.get(i).item
						// A newer change may be waiting for the request timer, before dropOutdatedResponses takes effect.
						if (objectAccessFollower.__pendingIds.indexOf(item.m_objectId) < 0){
							objectAccessFollower.applyAccess(item.m_objectId, item.m_accessLevel, item.m_isSystem === true)
						}
					}
				}
			}
		}

		// Asked again some time later or with the next change of the list; the server checks the access when the document is saved
		function onError(message, type){
			objectAccessFollower.__pendingIds = objectAccessFollower.__pendingIds.concat(objectAccessFollower.__requestedIds)
			objectAccessFollower.__requestedIds = []
			retryTimer.restart()
			console.warn("The access to the open documents of '" + objectAccessFollower.collectionId + "' could not be read:", message)
		}
	}
}
