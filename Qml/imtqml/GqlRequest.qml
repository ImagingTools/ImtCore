import QtQuick 2.12
import "GqlTransport.js" as GqlTransport

/*
	imtqml::CGqlRequest for an application without the C++ of ImtCore.
*/
QtObject {
	id: root

	property string json
	property string state

	// The X-Request-ID of the request the last reply answers: several requests may be on their way at once
	property string replyRequestId

	// The HTTP status of the last reply, 0 if the server did not answer
	property int httpStatus: 0

	function setGqlQuery(query, headers){
		root.state = "Loading"

		return GqlTransport.post(root, query, headers, function(status, json, requestId){
			// Destroyed while the request was on its way
			if (!root){
				return
			}

			// Known before the state changes: the handlers of the state tell the replies apart by it
			root.replyRequestId = requestId
			root.httpStatus = status

			// Concurrent replies can have the same outcome. Each must notify the sender.
			root.state = "Loading"

			if (status === 401){
				root.state = "Unauthorized"
			}
			else if (status === 403){
				root.state = "Forbidden"
			}
			else if (status === 200 && json !== ""){
				root.json = json
				root.state = "Ready"
			}
			else{
				// Every outcome has to leave "Loading"
				root.state = "Error"
			}
		})
	}
}
