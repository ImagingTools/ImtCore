import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcolgui 1.0
import imtcontrols 1.0
import imtbaseDocumentRevisionSdl 1.0

CollectionViewCommandsDelegateBase {
	id: collectionViewCommandsDelegateBase;

	property DocumentService documentManager: null;

	/*deprecated*/property string documentTypeId;
	/*deprecated*/property string viewTypeId;

	property string documentManagerId: collectionId;
	// The field of the elements that names the document in its tab.
	property string nameFieldId: "name";
	// Permission area of the revisions of the collection, e.g. "/SensorManagement/Revisions".
	property string revisionsPermissionPath: "";

	property var documentTypeIds: [];
	/*deprecated*/property var documentViewTypeIds: [];
	property var documentViewsComp: [];
	property var documentDataControllersComp: [];
	property var documentValidatorsComp: [];
	
	property bool isSingleDocumentMode: false

	Component.onCompleted: {
		updateDocumentService()
	}

	onDocumentManagerIdChanged: {
		updateDocumentService()
	}
	
	function updateDocumentService(){
		let documentManager = MainDocumentService.getDocumentService(documentManagerId);
		if (documentManager){
			collectionViewCommandsDelegateBase.documentManager = documentManager;
			registerDocumentViews()
		}
	}

	Connections {
		target: collectionViewCommandsDelegateBase.collectionView && collectionViewCommandsDelegateBase.collectionView.dataController ? collectionViewCommandsDelegateBase.collectionView.dataController : undefined
		function onElementsRemoved(elementIds){
			if (collectionViewCommandsDelegateBase.documentManager){
				for (let i = 0; i < elementIds.length; ++i){
					let index = collectionViewCommandsDelegateBase.documentManager.getDocumentIndexByDocumentId(elementIds[i])
					if (index >= 0){
						collectionViewCommandsDelegateBase.documentManager.closeDocument(elementIds[i], true)
					}
				}
			}
		}
	}

	function registerDocumentViews() {
		if (!documentManager){
			return
		}

		for (let i = 0; i < documentTypeIds.length; i++){
			let documentTypeId = documentTypeIds[i];
			if (documentViewsComp.length > i){
				let documentViewComp = documentViewsComp[i];
				if (!documentManager.registerDocumentView(documentTypeId, documentViewComp)){
					console.error("Unable to register view for document type ID: '" +documentTypeId+"'")
				}
			}

			if (documentDataControllersComp.length > i){
				let documentDataControllerComp = documentDataControllersComp[i];
				documentManager.registerDocumentDataController(documentTypeId, documentDataControllerComp);
			}

			if (documentValidatorsComp.length > i){
				let documentValidatorComp = documentValidatorsComp[i];
				documentManager.registerDocumentValidator(documentTypeId, documentValidatorComp);
			}
		}
	}

	function getDocumentTypeIdIndex(typeId){
		for (let i = 0; i < documentTypeIds.length; i++){
			if (typeId === documentTypeIds[i]){
				return i;
			}
		}

		return -1;
	}

	function getHeaders(){
		return {};
	}

	function createNewObject(typeId){
		if (documentManager){
			documentManager.insertNewDocument(typeId);
		}
		else{
			console.error("Unable to create new object with type-ID: '"+ typeId + "' . Error: Document manager is invalid")
		}
	}

	function openDocumentEditor(objectId, typeId, documentName){
		if (!documentManager){
			console.log("Unable to open document editor for type-ID: '" + typeId + "'. Error: Document manager is invalid")
			return
		}

		if (isSingleDocumentMode){
			let openedDocumentIds = documentManager.getOpenedDocumentIds()
			for (let i = 0; i < openedDocumentIds.length; ++i){
				documentManager.closeDocument(openedDocumentIds[i], true)
			}
		}

		// Pass row name when known (e.g. Services grid) so MultiDoc tabs do not fall back to
		// "<no name>" when GetObjectVisualStatus / GetService are slow or unavailable
		// (agent disconnected). Topology already did openDocument(id, type, name).
		if (documentName !== undefined && documentName !== null && documentName !== "")
			documentManager.openDocument(objectId, typeId, documentName);
		else
			documentManager.openDocument(objectId, typeId);
		NavigationController.push(documentManagerId+"/"+typeId+"/"+objectId)
	}

	function onEdit(){
		let elementsModel = collectionViewCommandsDelegateBase.collectionView.table.elements;
		if (!elementsModel){
			console.error("Unable to edit document. Error: Elements for collection view is invalid");
			return;
		}

		let indexes = collectionViewCommandsDelegateBase.collectionView.table.getSelectedIndexes();
		for (let i = 0; i < indexes.length; i++){
			let index = indexes[i];
			if (elementsModel.containsKey("id", index)){
				let itemId = elementsModel.getData("id", index);
				let typeId = elementsModel.getData("typeId", index);
				let documentName = ""
				let accessLevel = elementsModel.containsKey("sharingAccess", index) ? String(elementsModel.getData("sharingAccess", index)) : ""
				let isSystem = elementsModel.containsKey("isSystem", index) ? elementsModel.getData("isSystem", index) === true : false
				if (collectionViewCommandsDelegateBase.documentManager){
					collectionViewCommandsDelegateBase.documentManager.setObjectReadOnly(itemId, accessLevel === "View", isSystem)
				}

				if (elementsModel.containsKey(nameFieldId, index))
					documentName = elementsModel.getData(nameFieldId, index)
				else if (elementsModel.containsKey("mainText", index))
					documentName = elementsModel.getData("mainText", index)

				if (documentTypeIds.length === 0){
					collectionViewCommandsDelegateBase.openDocumentEditor(itemId, documentTypeId, documentName);
					return;
				}

				let typeIdindex = getDocumentTypeIdIndex(typeId);
				if (typeIdindex < 0){
					console.error('Document with type-ID: "', typeId ,'" unsupported');
				}
				else{
					collectionViewCommandsDelegateBase.openDocumentEditor(itemId, documentTypeIds[typeIdindex], documentName);
				}
			}
		}
	}

	function onRevision(){
		let elementsModel = collectionViewCommandsDelegateBase.collectionView.table.elements;
		if (!elementsModel){
			console.error("Unable to get revisions for document. Error: Elements for collection view is invalid");
			return;
		}

		let indexes = collectionViewCommandsDelegateBase.collectionView.table.getSelectedIndexes();
		if (indexes.length > 0){
			let index = indexes[0];
			if (elementsModel.containsKey("id", index)){
				let documentId = elementsModel.getData("id", index);
				let accessLevel = elementsModel.containsKey("sharingAccess", index) ? String(elementsModel.getData("sharingAccess", index)) : ""
				ModalDialogManager.openDialog(documentRevisionDialogComp, {"documentId": documentId, "isReadOnly": accessLevel === "View"});
			}
		}
	}

	function onNew(){
		if (documentTypeIds.length > 1){
			// dialog
			// collectionViewCommandsDelegateBase.createNewObject(documentTypeIds);
		}
		else{
			if (documentTypeIds.length > 0){
				collectionViewCommandsDelegateBase.createNewObject(documentTypeIds[0]);
			}
			else{
				collectionViewCommandsDelegateBase.createNewObject(documentTypeId);
			}
		}
	}

	Component {
		id: documentRevisionDialogComp;

		DocumentRevisionDialog {
			collectionId: collectionViewCommandsDelegateBase.collectionId
			revisionsPermissionPath: collectionViewCommandsDelegateBase.revisionsPermissionPath
			function getHeaders(){
				return collectionViewCommandsDelegateBase.getHeaders();
			}
		}
	}
}

