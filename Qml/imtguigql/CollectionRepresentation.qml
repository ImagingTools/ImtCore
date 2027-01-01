import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0
import imtguigql 1.0
import imtgui 1.0
import imtbaseImtCollectionSdl 1.0
import imtbaseImtBaseTypesSdl 1.0

Item {
	id: root;
	
	property string collectionId: "";
	
	property string gqlGetListCommandId: collectionId + "List";
	property string gqlImportCommandId: collectionId + "Import";
	property string gqlExportCommandId: collectionId + "Export";

	property TreeItemModel elementsModel: TreeItemModel {}
	property var elementsSource: null
	property var headersModel: null
	property TreeItemModel notificationModel: TreeItemModel {}
	
	property var additionalFieldIds: []
	property var requestedFields: []
	property var permissionPaths: ({})

	signal removed()
	signal elementsRemoved(var elementIds)
	signal elementSetRemoved()
	signal elementSetRemoveFailed(string message)
	
	signal renamed(string objectId, string newName);
	signal imported(string objectId);
	signal exported(string fileName, string data);
	signal descriptionSetted(string objectId, string description);
	signal headersReceived(var headers);
	signal elementsReceived(var elements);
	signal objectMetaInfoReceived(var metaInfoData);
	signal objectMetaInfoReceiveFailed(string message);
	signal visualStatusReceived(string objectId, string icon, string text, string description)
	signal visualStatusReceiveFailed(string objectId, string errorMessage)

	signal elementsDuplicated()
	signal elementsDuplicateFailed(string message)

	// A request for the headers or the elements is under way. A view that is connected later has missed beginUpdate()
	property bool isUpdating: false

	signal beginUpdate();
	signal endUpdate();
	// The headers or the elements could not be loaded, with the reason
	signal loadFailed(string message);

	Component {
		id: selectionParamsComp
		ParamsSet {
		}
	}

	Component {
		id: parameterComp
		Parameter {
		}
	}

	ParamsSetController {
		id: paramsSetController
	}

	function createSelectionParams(collectionFilter, documentFilter){
		let selectionParams = selectionParamsComp.createObject(root)
		paramsSetController.paramsSet = selectionParams

		if (collectionFilter){
			paramsSetController.addParam("ComplexFilter", "ComplexFilter", "", "",  collectionFilter.toJson())
		}

		if (documentFilter){
			paramsSetController.addParam("DocumentFilter", "DocumentFilter", "", "", documentFilter.toJson())
		}

		return selectionParams
	}

	function importObject(typeId, name, description, b64encoded, mimeType){
		importObjectInput.m_typeId = typeId
		importObjectInput.m_name = name
		importObjectInput.m_description = description
		importObjectInput.m_fileData = b64encoded
		importObjectInput.m_mimeType = mimeType
		importObjectRequest.send(importObjectInput)
	}
	
	function exportObject(objectId, mimeType, additionalParamsObj){
		exportObjectInput.m_objectId = objectId
		exportObjectInput.m_mimeType = mimeType
		exportObjectRequest.send(exportObjectInput)
	}

	function getObjectMetaInfo(objectId){
		getElementMetaInfoInput.m_elementId = objectId
		getElementMetaInfoRequest.send(getElementMetaInfoInput)
	}

	function getObjectVisualStatus(objectId, typeId){
		objectVisualStatusInput.m_objectId = objectId
		objectVisualStatusInput.m_typeId = typeId
		getObjectVisualStatusRequest.send(objectVisualStatusInput)
	}

	function duplicateElements(elementIds, name){
		duplicateElementsInput.m_elementIds = elementIds
		duplicateElementsInput.m_name = name
		duplicateElementsRequest.send(duplicateElementsInput)
	}

	onCollectionIdChanged: {
		updateModel();
	}
	
	onBeginUpdate: {
		root.isUpdating = true
	}

	onEndUpdate: {
		root.isUpdating = false
		internal.elementsUpdatingBlock = false;
	}
	
	QtObject {
		id: internal;

		property bool elementsUpdatingBlock: false;
		property bool headersUpdatingBlock: false;
	}

	function addAdditionalInputParams(inputParams){
		// override for derived implementations
	}

	function updateModel(){
		getCollectionHeaders()
	}
	
	// The view shows the reason in place of an empty list; a list with rows keeps them and gets a popup
	function reportLoadFailure(message){
		if (root.elementsModel && root.elementsModel.getItemsCount() > 0){
			PopupManager.addErrorMessage(message, true)
		}

		root.loadFailed(message)
	}

	function getCollectionHeaders(){
		root.beginUpdate();
		getCollectionHeadersInput.m_collectionId = collectionId
		getCollectionHeadersRequest.send(getCollectionHeadersInput)
	}

	function updateElements(count, offset, paramsSet){
		if (internal.elementsUpdatingBlock){
			return;
		}

		if (root.collectionId === ""){
			console.error("Unable to update elements 'collectionId' is empty!");
			return;
		}

		root.beginUpdate();
		elementsGqlModel.gqlCommandId = gqlGetListCommandId;
		collectionParams.m_collectionId = root.collectionId
		collectionParams.m_count = count
		collectionParams.m_offset = offset
		collectionParams.m_selectionParams = paramsSet

		elementsGqlModel.send(collectionParams)
	}
	
	function clearElements(){
		if (elementsModel){
			elementsModel.clear()
			elementsModel = null
		}
		elementsSource = null
		
		if (notificationModel){
			notificationModel.clear()
			notificationModel = null
		}

		elementsReceived(elementsModel)
	}
	
	function getElementsRepresentation(){
		return root.elementsModel;
	}

	function publishElements(items){
		// TODO: remove bullshit
		//if (!root.canUpdateElementsInPlace(items)){
			root.elementsModel = items;
			root.elementsSource = null;
			root.elementsReceived(root.elementsModel);
			return;
		//}

		/*root.elementsModel.setUpdateEnabled(false);
		let count = items.getItemsCount();
		for (let i = 0; i < count; i++){
			root.copyElementRow(i, items);
		}
		root.elementsModel.setUpdateEnabled(true);
		root.elementsSource = items;
		root.elementsReceived(root.elementsModel);*/
	}

	function canUpdateElementsInPlace(items){
		if (!items || !root.elementsModel || items === root.elementsModel){
			return false;
		}
		if (!items.getItemsCount || !root.elementsModel.getItemsCount){
			return false;
		}
		if (root.elementsModel.getItemsCount() === 0 || root.elementsModel.getItemsCount() !== items.getItemsCount()){
			return false;
		}
		return true;
	}

	function copyElementRow(index, items){
		let keys = items.getKeys(index);
		for (let k = 0; k < keys.length; k++){
			let key = keys[k];
			if (key === "item"){
				continue;
			}
			let value = items.getData(key, index);
			if (value === null || value === undefined || typeof value !== "object"){
				root.elementsModel.setData(key, value, index);
			}
		}

		// Desktop CTreeItemModel has no get(): its rows hold no item objects.
		if (typeof items.get !== "function" || typeof root.elementsModel.get !== "function"){
			return;
		}

		let targetRow = root.elementsModel.get(index);
		let sourceRow = items.get(index);
		if (targetRow && sourceRow && targetRow.item && sourceRow.item){
			root.copyItemFields(targetRow.item, sourceRow.item);
		}
	}

	function copyItemFields(targetItem, sourceItem){
		let ids = ["id", "name", "typeId"];
		if (root.headersModel && root.headersModel.getItemsCount){
			for (let i = 0; i < root.headersModel.getItemsCount(); i++){
				let header = root.headersModel.get(i);
				if (header && header.item && header.item.m_id){
					ids.push(header.item.m_id);
				}
			}
		}
		for (let i = 0; i < root.additionalFieldIds.length; i++){
			ids.push(root.additionalFieldIds[i]);
		}
		for (let i = 0; i < ids.length; i++){
			let prop = "m_" + ids[i];
			if (sourceItem[prop] !== undefined){
				targetItem[prop] = sourceItem[prop];
			}
		}
	}

	function removeElements(elementIds){
		removeElementsInput.m_elementIds = elementIds
		removeGqlSender.elementIds = elementIds
		removeGqlSender.send(removeElementsInput)
	}

	// Without a filter no selection parameters are sent: the server takes only their absence for all objects
	function removeElementSet(collectionFilter){
		removeElementSetInput.m_selectionParams = collectionFilter ? createSelectionParams(collectionFilter, null) : null
		removeElementSetSender.send(removeElementSetInput)
	}
	
	function setElementName(objectId, name){
		setObjectNameInput.m_objectId = objectId
		setObjectNameInput.m_name = name
		setObjectNameRequest.send(setObjectNameInput)
	}
	
	function setElementDescription(objectId, description){
		setObjectDescriptionInput.m_objectId = objectId
		setObjectDescriptionInput.m_description = description
		setObjectDescriptionRequest.send(setObjectDescriptionInput)
	}

	function restoreObjectSet(collectionFilter){
		restoreObjectSetInput.m_selectionParams = collectionFilter ? createSelectionParams(collectionFilter, null) : null
		restoreObjectSetRequest.send(restoreObjectSetInput)
	}
	
	function restoreObjects(objectIds){
		restoreObjectsInput.m_objectIds = objectIds
		restoreObjectsRequest.send(restoreObjectsInput)
	}

	function getHeaders(){
		return {}
	}
	
	RemoveElementsInput {
		id: removeElementsInput
		m_collectionId: root.collectionId
	}
	
	RemoveElementSetInput {
		id: removeElementSetInput
		m_collectionId: root.collectionId
	}
	
	RestoreObjectsInput {
		id: restoreObjectsInput
		m_collectionId: root.collectionId
	}
	
	RestoreObjectSetInput {
		id: restoreObjectSetInput
		m_collectionId: root.collectionId
	}

	GetElementMetaInfoInput {
		id: getElementMetaInfoInput
		m_collectionId: root.collectionId
	}

	DuplicateElementsInput {
		id: duplicateElementsInput
		m_collectionId: root.collectionId
	}

	GqlSdlRequestSender {
		id: duplicateElementsRequest
		gqlCommandId: ImtbaseImtCollectionSdlCommandIds.s_duplicateElements
		permissionPath: root.permissionPaths[gqlCommandId] || ""

		sdlObjectComp: Component {
			DuplicateElementsPayload {
				onFinished: {
					if (m_success){
						root.elementsDuplicated()
					}
					else{
						const message = qsTr("Not all items were copied. Some copies may already exist. Check the list before trying again.")
						PopupManager.addErrorMessage(message, true)
						root.elementsDuplicateFailed(message)
					}
				}
			}
		}

		function getHeaders(){
			return root.getHeaders();
		}
	}

	GqlSdlRequestSender {
		id: getElementMetaInfoRequest
		gqlCommandId: ImtbaseImtCollectionSdlCommandIds.s_getElementMetaInfo
		permissionPath: root.permissionPaths[gqlCommandId] || ""

		sdlObjectComp: Component {
			GetElementMetaInfoPayload {
				onFinished: {
					root.objectMetaInfoReceived(m_elementMetaInfo)
				}
			}
		}

		onFinished: {
			if (status < 0){
				root.objectMetaInfoReceiveFailed("")
			}
		}

		function getHeaders(){
			return root.getHeaders();
		}
	}
	
	GqlSdlRequestSender {
		id: restoreObjectsRequest
		gqlCommandId: ImtbaseImtCollectionSdlCommandIds.s_restoreObjects
		permissionPath: root.permissionPaths[gqlCommandId] || ""

		requestType: 1
		sdlObjectComp: Component {
			RestoreObjectsPayload {}
		}

		function getHeaders(){
			return root.getHeaders();
		}
	}
	
	GqlSdlRequestSender {
		id: restoreObjectSetRequest
		gqlCommandId: ImtbaseImtCollectionSdlCommandIds.s_restoreObjectSet
		permissionPath: root.permissionPaths[gqlCommandId] || ""

		requestType: 1
		sdlObjectComp: Component {
			RestoreObjectSetPayload {}
		}

		function getHeaders(){
			return root.getHeaders();
		}
	}
	
	GqlSdlRequestSender {
		id: removeElementSetSender
		gqlCommandId: ImtbaseImtCollectionSdlCommandIds.s_removeElementSet
		permissionPath: root.permissionPaths[gqlCommandId] || ""

		requestType: 1
		sdlObjectComp: Component {
			RemoveElementSetPayload {
				onFinished: {
					if (m_success){
						root.elementSetRemoved()
					}
					else{
						let message = qsTr("Unable to remove elements")
						root.elementSetRemoveFailed(message)
					}
				}
			}
		}

		function getHeaders(){
			return root.getHeaders();
		}
	}
	
	GqlSdlRequestSender {
		id: removeGqlSender
		gqlCommandId: ImtbaseImtCollectionSdlCommandIds.s_removeElements
		permissionPath: root.permissionPaths[gqlCommandId] || ""

		requestType: 1
		sdlObjectComp: Component {
			RemoveElementsPayload {
				onFinished: {
					// Only notify UI on success — otherwise Topology would clear selection /
					// reload as if the service were gone while it still exists on the agent.
					if (m_success){
						root.elementsRemoved(removeGqlSender.elementIds)
						root.removed()
					}
				}
			}
		}

		property var elementIds: []
		function getHeaders(){
			return root.getHeaders();
		}
	}
	
	SetObjectNameInput {
		id: setObjectNameInput
		m_collectionId: root.collectionId
	}
	
	GqlSdlRequestSender {
		id: setObjectNameRequest
		gqlCommandId: ImtbaseImtCollectionSdlCommandIds.s_setObjectName
		permissionPath: root.permissionPaths[gqlCommandId] || ""

		requestType: 1
		sdlObjectComp: Component {
			SetObjectNamePayload {
				onFinished: {
					root.renamed(m_objectId, m_name)
				}
			}
		}

		function getHeaders(){
			return root.getHeaders();
		}
	}

	SetObjectDescriptionInput {
		id: setObjectDescriptionInput
		m_collectionId: root.collectionId
	}
	
	ObjectVisualStatusInput {
		id: objectVisualStatusInput
		m_collectionId: root.collectionId
	}

	GqlSdlRequestSender {
		id: getObjectVisualStatusRequest
		gqlCommandId: ImtbaseImtCollectionSdlCommandIds.s_getObjectVisualStatus
		permissionPath: root.permissionPaths[gqlCommandId] || ""

		sdlObjectComp: Component {
			VisualStatus {
				onFinished: {
					root.visualStatusReceived(m_objectId, m_icon, m_text, m_description)
				}
			}
		}
		
		function onError(message, type){
			// Match ObjectVisualStatusProvider contract: (objectId, errorMessage).
			root.visualStatusReceiveFailed(objectVisualStatusInput.m_objectId, message)
		}
		
		function getHeaders(){
			return root.getHeaders()
		}
	}

	GqlSdlRequestSender {
		id: setObjectDescriptionRequest
		gqlCommandId: ImtbaseImtCollectionSdlCommandIds.s_setObjectDescription
		permissionPath: root.permissionPaths[gqlCommandId] || ""

		requestType: 1
		sdlObjectComp: Component {
			SetObjectDescriptionPayload {
				onFinished: {
					root.descriptionSetted(m_objectId, m_description)
				}
			}
		}

		function getHeaders(){
			return root.getHeaders();
		}
	}

	GetCollectionHeadersInput {
		id: getCollectionHeadersInput
	}

	GqlSdlRequestSender {
		id: getCollectionHeadersRequest
		gqlCommandId: ImtbaseImtCollectionSdlCommandIds.s_getCollectionHeaders
		permissionPath: root.permissionPaths[gqlCommandId] || ""

		sdlObjectComp: Component {
			GetCollectionHeadersPayload {
				onFinished: {
					root.headersModel = m_headers
					root.headersReceived(m_headers)
				}
			}
		}

		// Failure only: on success the elements request already began its own cycle.
		onFinished: {
			if (status < 0){
				root.endUpdate();
			}
		}

		function onError(message, type){
			root.reportLoadFailure(message)
			getCollectionHeadersRequest.finished(-1)
		}

		// HTTP headers
		function getHeaders(){
			return root.getHeaders();
		}
	}

	CreateSubCollectionInput {
		id: collectionParams
	}

	function getRequestedFields(){
		if (requestedFields.length > 0){
			return requestedFields
		}

		let retVal = ["id", "name", "typeId"]
		
		if (root.headersModel){
			for(let i = 0; i < root.headersModel.getItemsCount(); i++){
				let headerInfo = root.headersModel.get(i).item
				retVal.push(headerInfo.m_id)
			}
		}
		
		for (let i = 0; i < root.additionalFieldIds.length; i++){
			retVal.push(root.additionalFieldIds[i])
		}

		return retVal
	}

	GqlRequestSender {
		id: elementsGqlModel;
		gqlCommandId: root.gqlGetListCommandId;
		dropOutdatedResponses: true
		permissionPath: root.permissionPaths[gqlCommandId] || ""

		function onError(message, type){
			root.reportLoadFailure(message)
		}
		
		function createQueryParams(query, params){
			var viewParams = Gql.GqlObject("viewParams");

			var inputParams = Gql.GqlObject("input");
			inputParams.fromObject(params);

			root.addAdditionalInputParams(inputParams)
			query.AddParam(inputParams);
			
			var queryFields = Gql.GqlObject("items");
			let requestedFields = root.getRequestedFields()

			for (let i = 0; i < requestedFields.length; ++i){
				// "tags" is a nested list in the SDL, so it needs a sub-selection instead of a plain field
				if (requestedFields[i] === "tags"){
					let tagsField = Gql.GqlObject("tags")
					tagsField.InsertField("id")
					tagsField.InsertField("name")
					tagsField.InsertField("color")
					tagsField.InsertField("isSystem")
					queryFields.InsertFieldObject(tagsField)
				}
				else{
					queryFields.InsertField(requestedFields[i])
				}
			}

			query.AddField(queryFields);
		}
		
		function onResult(data){
			if (data.containsKey("notification")){
				root.notificationModel = data.getData("notification");
			}
			
			if (data.containsKey("items")){
				root.publishElements(data.getData("items"))
			}
		}
		
		function getHeaders(){
			return root.getHeaders();
		}
		
		onStateChanged: {
			if (state !== "Loading" && elementsGqlModel.isLatestResponse()){
				root.endUpdate();
			}
		}
	}

	ImportObjectInput {
		id: importObjectInput
		m_collectionId: root.collectionId
	}

	GqlSdlRequestSender {
		id: importObjectRequest
		gqlCommandId: ImtbaseImtCollectionSdlCommandIds.s_importObject
		permissionPath: root.permissionPaths[gqlCommandId] || ""

		requestType: 1
		sdlObjectComp: Component {
			ImportObjectPayload {
				onFinished: {
					root.imported("")
				}
			}
		}
	}

	ExportObjectInput {
		id: exportObjectInput
		m_collectionId: root.collectionId
	}

	GqlSdlRequestSender {
		id: exportObjectRequest
		gqlCommandId: ImtbaseImtCollectionSdlCommandIds.s_exportObject
		releasePreviousResponse: true
		permissionPath: root.permissionPaths[gqlCommandId] || ""
		
		sdlObjectComp: Component {
			ExportObjectPayload {
				onFinished: {
					root.exported(m_fileName, m_fileData)
				}
			}
		}
	}
}
