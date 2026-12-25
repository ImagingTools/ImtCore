import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtguigql 1.0


/**
	Usage example:
	
	Component.onCompleted: {
		requestSender.send();
	}
	
	GqlSdlRequestSender {
		id: requestSender;
		gqlCommandId: <GQL-command>;
		sdlObjectComp:
			Component {
			AuthorizationPayload {
				onFinished: {
					// processing ...
				}
			}
		}
	}
*/

GqlRequest {
	id: root;
	
	property string gqlCommandId;
	property int requestType: 0; // 0 - Query, 1 - Mutation, 2 - Subscription
	property string permissionPath

	// The user is told that a request ended without an answer: a mutation is an action of the user, a query usually an
	// update in the background. Set it to false for a mutation in the background
	property bool reportMissingAnswer: root.requestType === 1

	/**
		SDL object created from sdlObjectComp
	*/
	property var sdlObject: null;

	// Enable for handlers that only copy data from the response or use it synchronously.
	property bool releasePreviousResponse: false
	property QtObject __ownedResponse: null
	
	/**
		SDL structure that will come from the server
	*/
	property Component sdlObjectComp: null;
	property Component inputObjectComp: null;
	
	property var inputParams: Gql.GqlObject("input");

	// Unique ID of the last sent request (X-Request-ID header), e.g. a DocumentChanged notification names the request that made the change
	property string requestId: ""

	// The ID of the request whose answer onResult() or onError() handles now: one sender may have several requests on their way,
	// and they may answer in another order. The answer of the last request has responseRequestId === requestId
	property string responseRequestId: ""

	// Drops the answers of the requests sent before the last one: for a search, where only the last text counts
	property bool dropOutdatedResponses: false

	// True while the answer handled now is of the last request sent
	function isLatestResponse(){
		return root.responseRequestId === root.requestId
	}

	// Emitted once per request: -1 - error, 1 - success response. A request refused as Unauthorized
	// ends when the authorization decides: sent again with a new token, or onAuthorizationLost()
	signal finished(int status);

	// Calls onError() too when the session has ended: for a page that waits for the answer. The onError() of such a sender
	// must not emit finished() itself
	property bool reportLostSession: false

	// The request refused as Unauthorized is not sent again (the session ended): it fails
	function onAuthorizationLost(){
		if (root.reportLostSession){
			root.onError(qsTr("The server refused the request: the session of this page is no longer valid."), "")
		}
		root.finished(-1);
	}

	function addInputParam(id, value){
		inputParams.InsertField(id, value);
	}
	
	function onResult(data){
		// A resolver that failed server-side (dead DB connection, unhandled exception)
		// answers 200 with `data: { <command>: null }`. Routing that through onError()
		// rather than returning silently is what keeps callers - which clear their
		// `loading` flag in onError()/finished() - from waiting forever.
		if (!data){
			console.warn("GraphQL request returned no data:", root.gqlCommandId);
			root.onError(qsTr("The server returned no data. Please try again."), "");
			return;
		}

		if (root.sdlObjectComp){
			let previous = root.__ownedResponse
			let response = root.sdlObjectComp.createObject(root)
			root.__ownedResponse = root.releasePreviousResponse ? response : null
			root.sdlObject = response
			if (previous && root.releasePreviousResponse){
				previous.destroy()
			}
		}
		
		if (sdlObject){
			sdlObject.fromObject(data)
		}
		
		if (!sdlObject){
			root.finished(-1)
			return
		}

		root.finished(1);
	}
	
	// The text is the ID of the message: requests that fail together for one reason tell it once
	function onError(message, type){
		if (type == "Critical"){
			PopupManager.addErrorMessage(message, true, message);
		}
		else if (type == "Warning"){
			PopupManager.addWarningMessage(message, true);
		}
		else if (type == "Info"){
			PopupManager.addInfoMessage(message, true);
		}
		else if (type == "Error"){
			PopupManager.addErrorMessage(message, true, message);
		}
		else if (type === "" && root.reportMissingAnswer){
			PopupManager.addWarningMessage(message, true, message);
		}
		
		root.finished(-1);
	}
	
	function getHeaders(){
		return {};
	}
	
	// Returns the ID of the sent request, empty if the request was not sent
	function send(sdlInputObject){
		if (gqlCommandId == "" || gqlCommandId === undefined || gqlCommandId == null ){
			console.error("Unable to send request. Error: GraphQL command-ID is invalid.");
			root.onError("GraphQL command-ID is invalid", "");
			return "";
		}
		
		let type = "";
		if (root.requestType == 0){
			type = "query";
		}
		else if (root.requestType == 1){
			type = "mutation";
		}
		else if (root.requestType == 2){
			type = "subscription";
		}
		else{
			console.error("Unable to send request", root.gqlCommandId ,". Error: Request type is unsupported.");
			root.onError("Request type is unsupported", "");
			return "";
		}

		var query = Gql.GqlRequest(type, root.gqlCommandId);
		let gqlQuery = "";
		try {
			let gqlObject = Gql.GqlObject("input")
			if (sdlInputObject){
				gqlObject.fromObject(sdlInputObject)
				query.AddParam(gqlObject);
			}
			else if (inputObjectComp != null){
				let inputObject = inputObjectComp.createObject(root);
				gqlObject.fromObject(inputObject)
				query.AddParam(gqlObject);

				inputObject.destroy()
			}
			else{
				createQueryParams(query);
			}

			let requestedFields = getRequestedFields();
			if (requestedFields !== null){
				let fieldIds = requestedFields.GetFieldIds();
				for (let i = 0; i < fieldIds.length; i++){
					let fieldId = fieldIds[i];
					if (requestedFields.IsObject(fieldId)){
						query.AddField(requestedFields.GetFieldArgumentObjectPtr(fieldId));
					}
					else{
						query.AddField(Gql.GqlObject(fieldId));
					}
				}
			}

			gqlQuery = query.GetQuery();
		}
		catch (error){
			console.error("Unable to create request", root.gqlCommandId, ". Error:", error.message);
			root.onError(error.message, "Error");
			return "";
		}

		// A copy: the object getHeaders() returns may be shared, the headers of this request must not stay in it
		let headers = {}
		let customHeaders = root.getHeaders()
		for (let key in customHeaders){
			headers[key] = customHeaders[key]
		}

		if (root.permissionPath && root.permissionPath != "")
			headers["permissionPath"] = root.permissionPath

		root.requestId = UuidGenerator.generateUUID()
		headers["X-Request-ID"] = root.requestId

		root.setGqlQuery(gqlQuery, headers)

		return root.requestId
	}
	
	function createQueryParams(query){
		query.AddParam(inputParams);
	}
	
	// Fields of the returned GqlObject are the selection set of the command result, the object itself is not selected
	function getRequestedFields(){
		return null;
	}

	onStateChanged: {
		if (state === "Loading"){
			return
		}

		// A client that does not name the answered request (replyRequestId) answers the last one
		root.responseRequestId = root.replyRequestId ? root.replyRequestId : root.requestId
		if (root.dropOutdatedResponses && (state === "Ready" || state === "Error") && !root.isLatestResponse()){
			return
		}

		if (state === "Error"){
			// Transport-level failure (server unreachable, 5xx, empty body). It has no
			// type: this state is reached by every failed request, including startup
			// polling and background refreshes, and a message per attempt would bury
			// the UI. Only an action of the user reports it, see reportMissingAnswer;
			// every sender gets finished(-1).
			console.warn("GraphQL request failed:", root.gqlCommandId);
			root.onError(root.httpStatus === 413 ? qsTr("The data is too large for the server. Choose a smaller file.")
											 : qsTr("The server did not answer. Please check the connection and try again."), "");
		}
		else if (state === "Forbidden"){
			// Not refreshed: the authorization signs out. No modal, the request ends failed
			root.onAuthorizationLost();
		}
		else if (state === "Unauthorized"){
			// Not ended here: AuthorizationController sends it again after the refresh or calls onAuthorizationLost()
		}
		else if (state === "Ready"){
			let responseObj = null
			try{
				responseObj = JSON.parse(this.json)
			}
			catch(e){
				console.error("Unable convert json ", json, " to object", "Warning");
				console.error(e);
				root.onError(qsTr("Unable to read the server response"), "");
				return;
			}
			
			if (!responseObj){
				console.log("Unable convert json ", json, " to object", "Warning");
				root.onError(qsTr("Unable to read the server response"), "");
				return;
			}

			if ("errors" in responseObj){
				let errorsArray = responseObj["errors"];
				if (errorsArray && errorsArray.length > 0){
					let firstError = errorsArray[0];
					
					let message = "";
					if ("message" in firstError){
						message = firstError["message"];
					}
					
					let type = "";
					if ("extensions" in firstError && firstError["extensions"] && "type" in firstError["extensions"]){
						type = firstError["extensions"]["type"];
					}
					
					root.onError(message, type);
				}
				else{
					root.onError("Unknown error", "Error");
				}
				
				return;
			}
			
			if ("data" in responseObj){
				let dataObject = responseObj["data"];
				let itemObject = dataObject ? dataObject[root.gqlCommandId] : null;

				root.onResult(itemObject);
			}
			else{
				// 200 with neither "data" nor "errors" is still a terminal outcome.
				root.onResult(null);
			}
		}
	}
}
