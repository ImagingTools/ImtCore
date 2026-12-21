// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import com.imtcore.imtqml 1.0
import imtauthUserConnectionsSdl 1.0
import imtauthgui 1.0
import imtguigql 1.0

/**
 * The connections of the users to the organizations over GraphQL.
 *
 * Every call sends one request and answers once by its callback; the requests do not wait for each other.
 * A command the server refuses (success false or an error message) answers null with the error text.
 */
UserConnectionsApiClient {
	id: root

	property string permissionPath: ""

	readonly property int __defaultCount: 50

	property Component __senderComp: Component {
		GqlSdlRequestSender {
			id: sender
			permissionPath: root.permissionPath
			property var callback: null
			property string failureText: ""

			function complete(data, errorText) {
				var done = sender.callback
				if (!done)
					return
				sender.callback = null
				sender.destroy()
				done(data, errorText)
			}

			function onResult(data) {
				if (!data || data.errorMessage || data.success === false) {
					sender.complete(null, data && data.errorMessage ? data.errorMessage : sender.failureText)
					return
				}
				sender.complete(data, "")
			}

			function onError(message, type) {
				sender.complete(null, message || sender.failureText)
			}

			onFinished: {
				if (status < 0)
					sender.complete(null, sender.failureText)
			}
		}
	}

	// --- The signed in user ---
	function fetchMyConnections(request, callback) {
		var params = Gql.GqlObject("input")
		params.InsertField("text", request.text || "")
		params.InsertField("offset", request.offset || 0)
		params.InsertField("count", request.count >= 0 ? request.count : root.__defaultCount)
		root.__send(ImtauthUserConnectionsSdlCommandIds.s_getMyConnections, 0, params, root.__connectionsCallback(callback),
					qsTr("Could not load your organizations"))
	}

	// toAnswerOnly: the invitations only, which wait for the answer of the user
	function fetchMyConnectionRequests(request, callback) {
		var params = Gql.GqlObject("input")
		params.InsertField("toAnswerOnly", request.toAnswerOnly === true)
		params.InsertField("offset", request.offset || 0)
		params.InsertField("count", request.count >= 0 ? request.count : root.__defaultCount)
		root.__send(ImtauthUserConnectionsSdlCommandIds.s_getMyConnectionRequests, 0, params, root.__requestsCallback(callback),
					qsTr("Could not load your connection requests"))
	}

	// Only the code or only the organization is sent
	function requestConnection(connectionCode, tenantId, message, callback) {
		var params = Gql.GqlObject("input")
		if (connectionCode)
			params.InsertField("connectionCode", connectionCode)
		if (tenantId)
			params.InsertField("tenantId", tenantId)
		params.InsertField("message", message || "")
		root.__send(ImtauthUserConnectionsSdlCommandIds.s_requestConnection, 1, params, root.__requestIdCallback(callback),
					qsTr("Could not send the connection request"))
	}

	function cancelMyConnectionRequest(requestId, callback) {
		var params = Gql.GqlObject("input")
		params.InsertField("requestId", requestId)
		root.__send(ImtauthUserConnectionsSdlCommandIds.s_cancelMyConnectionRequest, 1, params, root.__commandCallback(callback),
					qsTr("Could not cancel the connection request"))
	}

	function answerConnectionInvitation(requestId, isAccepted, callback) {
		var params = Gql.GqlObject("input")
		params.InsertField("requestId", requestId)
		params.InsertField("isAccepted", isAccepted === true)
		root.__send(ImtauthUserConnectionsSdlCommandIds.s_answerConnectionInvitation, 1, params, root.__commandCallback(callback),
					qsTr("Could not answer the invitation"))
	}

	function removeMyConnection(tenantId, callback) {
		var params = Gql.GqlObject("input")
		params.InsertField("tenantId", tenantId)
		root.__send(ImtauthUserConnectionsSdlCommandIds.s_removeMyConnection, 1, params, root.__commandCallback(callback),
					qsTr("Could not remove the connection"))
	}

	// --- An organization ---
	function fetchUserConnections(tenantId, request, callback) {
		var params = Gql.GqlObject("input")
		params.InsertField("tenantId", tenantId)
		params.InsertField("text", request.text || "")
		params.InsertField("offset", request.offset || 0)
		params.InsertField("count", request.count >= 0 ? request.count : root.__defaultCount)
		root.__send(ImtauthUserConnectionsSdlCommandIds.s_getUserConnections, 0, params, root.__connectionsCallback(callback),
					qsTr("Could not load the connected users"))
	}

	// toAnswerOnly: the requests of the users only, which wait for the answer of the organization
	function fetchUserConnectionRequests(tenantId, request, callback) {
		var params = Gql.GqlObject("input")
		params.InsertField("tenantId", tenantId)
		params.InsertField("toAnswerOnly", request.toAnswerOnly === true)
		params.InsertField("text", request.text || "")
		params.InsertField("offset", request.offset || 0)
		params.InsertField("count", request.count >= 0 ? request.count : root.__defaultCount)
		root.__send(ImtauthUserConnectionsSdlCommandIds.s_getUserConnectionRequests, 0, params, root.__requestsCallback(callback),
					qsTr("Could not load the connection requests"))
	}

	function inviteUserConnection(tenantId, identifier, message, callback) {
		var params = Gql.GqlObject("input")
		params.InsertField("tenantId", tenantId)
		params.InsertField("identifier", identifier)
		params.InsertField("message", message || "")
		root.__send(ImtauthUserConnectionsSdlCommandIds.s_inviteUserConnection, 1, params, root.__requestIdCallback(callback),
					qsTr("Could not send the invitation"))
	}

	function answerUserConnectionRequest(tenantId, requestId, isApproved, callback) {
		var params = Gql.GqlObject("input")
		params.InsertField("tenantId", tenantId)
		params.InsertField("requestId", requestId)
		params.InsertField("isApproved", isApproved === true)
		root.__send(ImtauthUserConnectionsSdlCommandIds.s_answerUserConnectionRequest, 1, params, root.__commandCallback(callback),
					qsTr("Could not answer the connection request"))
	}

	function cancelUserConnectionInvitation(tenantId, requestId, callback) {
		var params = Gql.GqlObject("input")
		params.InsertField("tenantId", tenantId)
		params.InsertField("requestId", requestId)
		root.__send(ImtauthUserConnectionsSdlCommandIds.s_cancelUserConnectionInvitation, 1, params, root.__commandCallback(callback),
					qsTr("Could not cancel the invitation"))
	}

	function removeUserConnection(tenantId, userId, callback) {
		var params = Gql.GqlObject("input")
		params.InsertField("tenantId", tenantId)
		params.InsertField("userId", userId)
		root.__send(ImtauthUserConnectionsSdlCommandIds.s_removeUserConnection, 1, params, root.__commandCallback(callback),
					qsTr("Could not remove the connection"))
	}

	// =========================================================================
	// Transport
	// =========================================================================

	function __connectionsCallback(callback) {
		return function(data, errorText) {
			callback(data ? {"connections": data.connections || [], "totalCount": data.totalCount || 0} : null, errorText)
		}
	}

	function __requestsCallback(callback) {
		return function(data, errorText) {
			callback(data ? {"requests": data.requests || [], "totalCount": data.totalCount || 0} : null, errorText)
		}
	}

	function __requestIdCallback(callback) {
		return function(data, errorText) {
			callback(data ? {"requestId": data.requestId || ""} : null, errorText)
		}
	}

	function __commandCallback(callback) {
		return function(data, errorText) {
			callback(data ? {"success": true} : null, errorText)
		}
	}

	// requestType 0 reads, 1 changes
	function __send(command, requestType, params, callback, failureText) {
		var sender = root.__senderComp.createObject(root, {"gqlCommandId": command, "requestType": requestType, "callback": callback,
														   "failureText": failureText})
		if (!sender) {
			callback(null, failureText)
			return
		}
		sender.inputParams = params
		sender.send()
	}
}
