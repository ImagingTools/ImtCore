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

	// The server refused the question itself, e.g. it does not know the command
	property bool isRefused: false

	Connections {
		target: objectAccessFollower.collectionView
		ignoreUnknownSignals: true

		// The list may be hidden behind the document and read itself later
		function onCollectionOutdated(){
			requestTimer.start()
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

	function requestAccess(){
		if (!objectAccessFollower.documentManager || objectAccessFollower.isRefused){
			return
		}

		// A document service of the server follows the stored documents itself and asks for the access only
		let followsRevisions = objectAccessFollower.documentManager.followSourceRevision !== undefined
		if (!objectAccessFollower.accessKnown && !followsRevisions){
			return
		}

		let objectIds = objectAccessFollower.documentManager.getOpenedObjectIds()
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

	function followRevision(objectId, sourceRevision){
		if (objectAccessFollower.documentManager.followSourceRevision !== undefined){
			objectAccessFollower.documentManager.followSourceRevision(objectId, sourceRevision)
		}
	}

	GetDocumentAccessInput {
		id: accessInput
		m_collectionId: objectAccessFollower.collectionId
	}

	GqlSdlRequestSender {
		id: accessRequest
		gqlCommandId: ImtbaseImtCollectionSdlCommandIds.s_getDocumentAccess

		sdlObjectComp: Component {
			GetDocumentAccessPayload {
				onFinished: {
					for (let i = 0; m_items && i < m_items.count; ++i){
						let item = m_items.get(i).item
						objectAccessFollower.applyAccess(item.m_objectId, item.m_accessLevel, item.m_isSystem === true)
						objectAccessFollower.followRevision(item.m_objectId, item.m_sourceRevision)
					}
				}
			}
		}

		// The server checks the access again when the document is saved
		function onError(message, type){
			// Without a type the request ended without an answer
			objectAccessFollower.isRefused = type !== ""
			console.warn("The access to the open documents of '" + objectAccessFollower.collectionId + "' could not be read:", message)
		}
	}
}
