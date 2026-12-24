import QtQuick 2.12
import Qt.labs.platform

import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtguigql 1.0
import imtdocgui 1.0

QtObject {
	id: container;

	property string documentId;
	property string documentName;
	property string documentDescription;
	property string typeId;
	// Sent with the requests when given: tells the server which of the collections sharing the commands is meant
	property string collectionId;
	property Component documentModelComp;
	property var documentModel: null;
	
	property string gqlGetCommandId: "";
	property string gqlAddCommandId: "";
	property string gqlUpdateCommandId: "";

	property string getPermissionPath: "";
	property string addPermissionPath: "";
	property string updatePermissionPath: "";

	// Revision the model was read from or saved to, empty if the server does not tell it. It refuses to save an outdated one
	property string sourceRevision: ""
	// Set by the workspace of the document: a changed model is not replaced by a newer one of the server
	property bool isModelChanged: false

	// What the last save sent, kept while it is not known whether the server has stored it: its answer was lost
	property var unansweredModel: null
	property bool isAnswerLost: false
	property bool isInsertUnanswered: false

	property string subscriptionCommandId;

	property var getRequestInputParam: Gql.GqlObject("input");
	property var addRequestInputParam: Gql.GqlObject("input");
	property var updateRequestInputParam: Gql.GqlObject("input");

	signal beforeSaveModel();
	signal beforeInsertModel();

	signal saved(string id, string name);
	// Shown by the workspace of the document (DocumentService: documentOpeningFailed, documentSavingFailed)
	signal error(string message, string type);
	signal modelChanged();

	Component.onDestruction: {
		if (documentModel){
			documentModel.destroy();
		}
	}

	onDocumentModelChanged: {
		modelChanged()
	}

	onSubscriptionCommandIdChanged: {
		if (subscriptionCommandId !== ""){
			subscriptionClient.gqlCommandId = subscriptionCommandId;
		}
	}

	function getDocumentId(){
		return documentId;
	}
	
	function getDocumentName(){
		return documentName;
	}
	
	function getDocumentTypeId(){
		return typeId;
	}
	
	function getDocumentModel(){
		return documentModel;
	}
	
	function getDocumentDescription(){
		return documentDescription;
	}

	function parseGqlErrors(responseObj) {
		if (!("errors" in responseObj)) {
			return null;
		}

		let errorsArray = responseObj["errors"];
		if (Array.isArray(errorsArray)) {
			if (errorsArray.length === 0) {
				return null;
			}
			let firstError = errorsArray[0];
			let message = firstError["message"] || "";
			let type = (firstError["extensions"] && firstError["extensions"]["type"]) || "";
			return { message: message, type: type };
		}

		let message = errorsArray["message"] || "";
		let type = errorsArray["type"] || "";
		return { message: message, type: type };
	}
	
	function setupGetRequestInputData(){
		getRequestInputParam.InsertField ("id", getDocumentId());
		getRequestInputParam.InsertField("typeId", getDocumentTypeId());
		getRequestInputParam.InsertField("includeSourceRevision", true);
		if (collectionId !== ""){
			getRequestInputParam.InsertField("collectionId", collectionId);
		}
	}
	
	function setupAddRequestInputData(){
		addRequestInputParam.InsertField ("id", getDocumentId());
		addRequestInputParam.InsertField ("item", getDocumentModel());
		addRequestInputParam.InsertField("typeId", getDocumentTypeId());
		addRequestInputParam.InsertField("name", getDocumentName());
		addRequestInputParam.InsertField("description", getDocumentDescription());
		if (collectionId !== ""){
			addRequestInputParam.InsertField("collectionId", collectionId);
		}
	}
	
	function setupUpdateRequestInputData(){
		updateRequestInputParam.InsertField ("id", getDocumentId());
		updateRequestInputParam.InsertField ("item", getDocumentModel());
		updateRequestInputParam.InsertField("typeId", getDocumentTypeId());
		updateRequestInputParam.InsertField("name", getDocumentName());
		updateRequestInputParam.InsertField("description", getDocumentDescription());
		if (container.sourceRevision !== ""){
			updateRequestInputParam.InsertField("sourceRevision", container.sourceRevision);
		}
		if (collectionId !== ""){
			updateRequestInputParam.InsertField("collectionId", collectionId);
		}
	}
	
	function updateDocumentModel(){
		setupGetRequestInputData();
		
		gqlGetModel.getData();
	}

	// Reads the document again after a change of another user
	function followSourceRevision(revision){
		if (!revision || container.sourceRevision === "" || container.sourceRevision === revision || container.isModelChanged){
			return
		}

		gqlGetModel.isFollowing = true
		container.updateDocumentModel()
	}

	function rememberSentModel(isInsert){
		if (container.unansweredModel){
			container.unansweredModel.destroy()
		}

		let model = container.getDocumentModel()
		container.unansweredModel = model && model.copyMe !== undefined ? model.copyMe() : null
		container.isInsertUnanswered = isInsert
		container.isAnswerLost = false
	}

	// Is the stored document the one that was sent? Override it if the server changes the document when it stores it
	function isStoredAsSent(storedObject, sentObject){
		return container.isSameContent(storedObject, sentObject)
	}

	// An empty value may be left out of an answer
	function isSameContent(first, second){
		if (first === null || first === undefined || first === "" || second === null || second === undefined || second === ""){
			return container.isEmptyValue(first) && container.isEmptyValue(second)
		}

		if (typeof first !== "object" || typeof second !== "object"){
			return first === second
		}

		let keys = Object.keys(first).concat(Object.keys(second))
		for (let i = 0; i < keys.length; i++){
			if (keys[i] !== "__typename" && !container.isSameContent(first[keys[i]], second[keys[i]])){
				return false
			}
		}

		return true
	}

	function isEmptyValue(value){
		return value === null || value === undefined || value === "" || (Array.isArray(value) && value.length === 0)
	}

	function insertDocument(){
		if (container.isAnswerLost){
			storedRequest.ask(true)
			return
		}

		container.sendInsert()
	}

	function saveDocument(){
		if (container.isAnswerLost){
			storedRequest.ask(false)
			return
		}

		container.sendUpdate()
	}

	// The answer of the last save was lost and the server was asked for the document
	function repeatSave(isInsert, itemObject){
		container.isAnswerLost = false

		if (!itemObject){
			if (isInsert){
				container.sendInsert()
			}
			else{
				container.sendUpdate()
			}
			return
		}

		let revision = itemObject["sourceRevision"] ? String(itemObject["sourceRevision"]) : ""
		delete itemObject["sourceRevision"]

		// The ID of a new document is its own one, so the stored document can only be this one
		let isStored = isInsert
		if (!isStored && container.unansweredModel && revision !== container.sourceRevision){
			isStored = container.isStoredAsSent(itemObject, JSON.parse(container.unansweredModel.toJson()))
		}

		if (isStored){
			container.sourceRevision = revision

			let model = container.getDocumentModel()
			if (container.unansweredModel && model.isEqualWithModel(container.unansweredModel)){
				container.saved(container.getDocumentId(), "")
				return
			}
		}

		// A change of another user is refused by the server
		container.sendUpdate()
	}

	function sendInsert(){
		setupAddRequestInputData()
		
		beforeInsertModel();

		if (documentModel && documentModel.m_id !== undefined && documentModel.m_id !== null){
			documentModel.m_id = documentId;
		}

		container.rememberSentModel(true)
		gqlAddModel.save();
	}

	function sendUpdate(){
		setupUpdateRequestInputData()
		
		beforeSaveModel();

		if (documentModel && documentModel.m_id !== undefined && documentModel.m_id !== null){
			documentModel.m_id = documentId;
		}

		container.rememberSentModel(false)
		gqlUpdateModel.save();
	}

	function createDocumentModel(){
		if (documentModelComp){
			let objectData = documentModelComp.createObject(container);
			if (objectData.connectProperties){
				objectData.connectProperties();
			}

			if (objectData.m_id !== undefined){
				objectData.m_id = container.documentId
			}

			documentModel = objectData;
		}
		else{
			console.error("Unable to create document model for DocumentDataController. Error: 'documentModelComp' is invalid")
		}
	}

	// TODO: ???
	function getHeaders(){
		return {};
	}

	function __requestHeaders(permissionPath){
		let headers = container.getHeaders()
		if (headers && permissionPath){
			headers["permissionPath"] = permissionPath
		}

		return headers
	}

	function __noteLostAnswer(state){
		if (state === "Error"){
			container.isAnswerLost = true
		}
	}

	// Asks whether the last save has reached the server
	property GqlRequest storedRequest: GqlRequest {
		property bool isInsert: false

		function ask(isInsert){
			this.isInsert = isInsert

			container.setupGetRequestInputData()

			let query = Gql.GqlRequest("query", container.gqlGetCommandId)
			let queryFields = container.getBodyForGetModel()
			query.AddField(queryFields ? queryFields : Gql.GqlObject("item"))
			query.AddParam(container.getRequestInputParam)

			this.setGqlQuery(query.GetQuery(), container.__requestHeaders(container.getPermissionPath))
		}

		// Refused as Unauthorized and not sent again: the session ended or was replaced
		function onAuthorizationLost(){
			container.__reportFailure("Forbidden")
		}

		onStateChanged: {
			container.__reportFailure(state)
			if (state === "Ready"){
				let responseObj = JSON.parse(this.json)
				let itemObject = responseObj && responseObj["data"] ? responseObj["data"][container.gqlGetCommandId] : null
				let isFound = !container.parseGqlErrors(responseObj) && itemObject
				container.repeatSave(this.isInsert, isFound ? itemObject : null)
			}
		}
	}

	// The request ended without an answer to the command
	function __reportFailure(state){
		if (state === "Error"){
			container.error(qsTr("The server could not be reached. Please try again."), "Critical");
		}
		else if (state === "Forbidden"){
			container.error(qsTr("The server refused the request: the session of this page is no longer valid."), "Critical");
		}
	}

	property SubscriptionClient subscriptionClient: SubscriptionClient {
		onMessageReceived: {
		}
	}

	property GqlRequest gqlUpdateModel: GqlRequest {
		function save(){
			var query = Gql.GqlRequest("mutation", container.gqlUpdateCommandId);
			query.AddParam(container.updateRequestInputParam);

			var queryFields = Gql.GqlObject("updatedNotification");
			queryFields.InsertField("id");
			queryFields.InsertField("sourceRevision");
			query.AddField(queryFields);

			var gqlData = query.GetQuery();
			let headers = container.__requestHeaders(container.updatePermissionPath)

			this.setGqlQuery(gqlData, headers);
		}

		// Refused as Unauthorized and not sent again: the session ended or was replaced
		function onAuthorizationLost(){
			container.__reportFailure("Forbidden")
		}

		onStateChanged: {
			container.__noteLostAnswer(state)
			container.__reportFailure(state)
			if (state === "Ready"){
				let responseObj = JSON.parse(this.json)
				if (!responseObj){
					console.error("Unable convert json ", json, " to object")
					return;
				}

				let parsedError = container.parseGqlErrors(responseObj);
				if (parsedError) {
					container.error(parsedError.message, parsedError.type);
					return;
				}

				if ("data" in responseObj){
					let dataObject = responseObj["data"];

					if (container.gqlUpdateCommandId in dataObject){
						dataObject = dataObject[container.gqlUpdateCommandId];

						let documentId = "";

						if ("id" in dataObject){
							documentId = dataObject["id"]
						}

						container.sourceRevision = dataObject["sourceRevision"] ? String(dataObject["sourceRevision"]) : ""

						container.saved(documentId, "");
					}
				}
			}
		}
	}

	function getBodyForGetModel(){
		return null
	}

	property GqlRequest gqlGetModel: GqlRequest {
		// The document is open already and read again
		property bool isFollowing: false

		function getData(){
			var query = Gql.GqlRequest("query", container.gqlGetCommandId);

			var queryFields = container.getBodyForGetModel()
			if (!queryFields){
				queryFields = Gql.GqlObject("item");
			}
			query.AddField(queryFields);

			query.AddParam(container.getRequestInputParam);

			var gqlData = query.GetQuery();
			let headers = container.__requestHeaders(container.getPermissionPath)

			this.setGqlQuery(gqlData, headers);
		}

		// Refused as Unauthorized and not sent again: the session ended or was replaced
		function onAuthorizationLost(){
			container.__reportFailure("Forbidden")
		}

		onStateChanged: {
			let isFollowing = this.isFollowing
			if (state !== "Loading"){
				this.isFollowing = false
			}

			// The document stays as it is, the server refuses to save it when it is outdated
			if (isFollowing && (state === "Error" || state === "Forbidden")){
				return
			}

			container.__reportFailure(state)
			if (state === "Ready"){
				let responseObj = JSON.parse(this.json)
				if (!responseObj){
					console.error("Unable convert json ", json, " to object")
					return;
				}

				let parsedError = container.parseGqlErrors(responseObj);
				if (parsedError) {
					if (!isFollowing){
						container.error(parsedError.message, parsedError.type);
					}
					return;
				}

				// The user has begun to change the document while it was read
				if (isFollowing && container.isModelChanged){
					return
				}

				if ("data" in responseObj){
					let dataObject = responseObj["data"];
					let itemObject = dataObject[container.gqlGetCommandId];
					
					let objectData = container.documentModelComp.createObject(container);
					if (objectData){
						// The model of the document has no property for it
						let revision = itemObject["sourceRevision"] ? String(itemObject["sourceRevision"]) : ""
						delete itemObject["sourceRevision"]

						objectData.fromObject(itemObject);

						container.sourceRevision = revision

						let previousModel = container.documentModel
						container.documentModel = objectData;

						if (isFollowing && previousModel){
							previousModel.destroy()
						}
					}
				}
			}
		}
	}//GqlRequest itemModel

	property GqlRequest gqlAddModel: GqlRequest {
		function save(){
			var query = Gql.GqlRequest("mutation", container.gqlAddCommandId);
			query.AddParam(container.addRequestInputParam);

			var queryFields = Gql.GqlObject("addedNotification");
			queryFields.InsertField("id");
			queryFields.InsertField("sourceRevision");
			query.AddField(queryFields);

			var gqlData = query.GetQuery();
			let headers = container.__requestHeaders(container.addPermissionPath)

			this.setGqlQuery(gqlData, headers);
		}

		// Refused as Unauthorized and not sent again: the session ended or was replaced
		function onAuthorizationLost(){
			container.__reportFailure("Forbidden")
		}

		onStateChanged: {
			container.__noteLostAnswer(state)
			container.__reportFailure(state)
			if (state === "Ready"){
				let responseObj = JSON.parse(this.json)
				if (!responseObj){
					console.error("Unable convert json '", json, "' to object")
					return;
				}

				let parsedError = container.parseGqlErrors(responseObj);
				if (parsedError) {
					container.error(parsedError.message, parsedError.type);
					return;
				}

				if ("data" in responseObj){
					let dataObject = responseObj["data"];

					if (container.gqlAddCommandId in dataObject){
						dataObject = dataObject[container.gqlAddCommandId]
					}

					let documentId = ""

					if ("id" in dataObject){
						documentId = dataObject["id"];
					}

					container.sourceRevision = dataObject["sourceRevision"] ? String(dataObject["sourceRevision"]) : ""

					container.saved(documentId, "");
				}
			}
		}
	}
}
