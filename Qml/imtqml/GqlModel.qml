import QtQuick 2.12
import "GqlTransport.js" as GqlTransport

/*
	imtqml::CGqlModel for an application without the C++ of ImtCore: a TreeItemModel filled with the reply of a request.
*/
TreeItemModel {
	id: root

	property var responseContext: null

	// The HTTP status of the last reply, 0 if the server did not answer
	property int httpStatus: 0

	function setGqlQuery(query, headers, context){
		let requestContext = context === undefined ? null : context
		root.responseContext = requestContext
		root.state = "Loading"

		return GqlTransport.post(root, query, headers, function(status, json){
			// Destroyed while the request was on its way
			if (!root){
				return
			}

			root.responseContext = requestContext
			root.httpStatus = status

			if (status === 401){
				root.state = "Unauthorized"
			}
			else if (status === 403){
				root.state = "Forbidden"
			}
			else if (root.createFromJson(json)){
				// Each reply notifies, also after another one with the same outcome
				if (root.state === "Ready"){
					root.state = "Loading"
				}

				root.state = "Ready"
			}
			else{
				root.state = "Error"
			}
		})
	}

	// The session is common to all models and requests
	function SetGlobalAccessToken(token){
		XMLHttpRequest.QMLAuthToken = token ? String(token) : ""
	}

	function GetGlobalAccessToken(){
		return XMLHttpRequest.QMLAuthToken || ""
	}

	function SetRefreshToken(token){
		XMLHttpRequest.QMLAuthRefreshToken = token ? String(token) : ""
	}

	function SetProductId(productId){
		XMLHttpRequest.QMLProductId = productId ? String(productId) : ""
	}

	function GetProductId(){
		return XMLHttpRequest.QMLProductId || ""
	}
}
