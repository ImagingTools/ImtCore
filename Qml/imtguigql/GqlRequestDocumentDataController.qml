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

	// The answer to the insertion was lost: until an insertion succeeds it is not known whether the server has stored the
	// new document. The server refuses to insert it twice
	property bool isInsertUnanswered: false

	property string subscriptionCommandId;

	property var getRequestInputParam: Gql.GqlObject("input");
	property var addRequestInputParam: Gql.GqlObject("input");
	property var updateRequestInputParam: Gql.GqlObject("input");

	signal beforeSaveModel();
	signal beforeInsertModel();

	// What the model holds now is on its way to the server
	signal saveSent();
	// The server has stored what was sent. Emitted before saved(), while the model has the changes of the user only
	signal saveAnswered();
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
		if (collectionId !== ""){
			updateRequestInputParam.InsertField("collectionId", collectionId);
		}
	}
	
	function updateDocumentModel(){
		setupGetRequestInputData();
		
		gqlGetModel.getData();
	}

	function insertDocument(){
		if (container.isInsertUnanswered){
			storedRequest.ask()
			return
		}

		container.sendInsert()
	}

	function saveDocument(){
		container.sendUpdate()
	}

	function sendInsert(){
		setupAddRequestInputData()
		
		beforeInsertModel();

		if (documentModel && documentModel.m_id !== undefined && documentModel.m_id !== null){
			documentModel.m_id = documentId;
		}

		gqlAddModel.save();
		saveSent();
	}

	function sendUpdate(){
		setupUpdateRequestInputData()
		
		beforeSaveModel();

		if (documentModel && documentModel.m_id !== undefined && documentModel.m_id !== null){
			documentModel.m_id = documentId;
		}

		gqlUpdateModel.save();
		saveSent();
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

	// Asks whether the insertion has reached the server
	property GqlRequest storedRequest: GqlRequest {
		function ask(){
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
				if (isFound){
					container.sendUpdate()
				}
				else{
					container.sendInsert()
				}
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

						container.saveAnswered();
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
					let itemObject = dataObject[container.gqlGetCommandId];
					
					let objectData = container.documentModelComp.createObject(container);
					if (objectData){
						objectData.fromObject(itemObject);

						container.documentModel = objectData;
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
			if (state === "Error"){
				container.isInsertUnanswered = true
			}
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

					container.isInsertUnanswered = false
					container.saveAnswered();
					container.saved(documentId, "");
				}
			}
		}
	}
}
