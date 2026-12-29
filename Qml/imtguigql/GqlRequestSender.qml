import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtguigql 1.0


/**
    Usage example:

    GqlRequestSender {
        id: requestSender;
        requestType: 0; // Query
        gqlCommandId: "GetDocumentData";

        function createQueryParams(query, params){
            var inputParams = Gql.GqlObject("input");
            inputParams.InsertField("id", params["id"]);
            query.AddParam(inputParams);

            var queryFields = Gql.GqlObject("item");
            queryFields.InsertField("id");
            queryFields.InsertField("name");
            query.AddField(queryFields);
        }

        function onError(message, type){
            // Error handler
        }

        // Response format: {"data": {"GetDocumentData": { <Internal information> }}}

        // parameter data is <Internal information>
        function onResult(data){
            // Result handler
        }
    }
*/

GqlModel {
    id: root;

    property string gqlCommandId;
    property int requestType: 0; // 0 - Query, 1 - Mutation, 2 - Subscription
    property string permissionPath

    // Drops the answers of the requests sent before the last one: for a list, where only the last filter counts.
    // The context of an answer is then the number of its request instead of the params of send().
    property bool dropOutdatedResponses: false
    property int __requestNumber: 0

    // True while the answer handled now is of the last request sent
    function isLatestResponse(){
        return !root.dropOutdatedResponses || root.responseContext === root.__requestNumber
    }

    function onResult(data){}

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
    }

    function getHeaders(){
        let obj = {}
        return obj;
    }

    function send(params){
        if (gqlCommandId == "" || gqlCommandId === undefined || gqlCommandId == null ){
            console.error("Unable to send request. Error: GraphQL command-ID is invalid");
            return;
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
            return;
        }

        var query = Gql.GqlRequest(type, root.gqlCommandId);
        createQueryParams(query, params);

        let headers = root.getHeaders()
		if (headers && root.permissionPath && root.permissionPath != "")
			headers["permissionPath"] = root.permissionPath

        root.__requestNumber++
        root.setGqlQuery(query.GetQuery(), headers, root.dropOutdatedResponses ? root.__requestNumber : params)
    }

    function createQueryParams(query, params){}

    onStateChanged: {
        if (state === "Unauthorized" || state === "Forbidden"){
            // Auth recovery is owned by XmlHttpRequestProxy / AuthorizationController
            // (refresh + retry). Do not surface a generic network error here - the
            // request is transparently replayed once the token has been refreshed.
            return;
        }
        else if (state !== "Loading" && !root.isLatestResponse()){
            return;
        }
        else if (state === "Error"){
            root.onError(root.httpStatus === 413 ? qsTr("The data is too large for the server. Choose a smaller file.")
                                                 : qsTr("The server did not answer. Please check the connection and try again."), "Critical", root.responseContext);
        }
        else if (state === "Ready"){
            if (root.containsKey("errors")){
                let dataModelLocal = root.getData("errors");

                if (dataModelLocal.containsKey(root.gqlCommandId)){
                    dataModelLocal = dataModelLocal.getData(root.gqlCommandId);
                }

                let message = ""
                if (dataModelLocal.containsKey("message")){
                    message = dataModelLocal.getData("message");
                }

                let type = "";
                if (dataModelLocal.containsKey("type")){
                    type = dataModelLocal.getData("type");
                }
                else if (dataModelLocal.containsKey("extensions")){
                    // The server sends the type of an error in the extensions of the GraphQL error.
                    let extensionsModel = dataModelLocal.getTreeItemModel("extensions");
                    if (extensionsModel && extensionsModel.containsKey("type")){
                        type = extensionsModel.getData("type");
                    }
                }

                root.onError(message, type, root.responseContext);
            }

            else if (root.containsKey("data")){
                let dataModelLocal = root.getData("data")
                if (dataModelLocal.containsKey(root.gqlCommandId)){
                    let data = dataModelLocal.getData(root.gqlCommandId)

                    root.onResult(data, root.responseContext);
                }
            }
        }
    }
}
