// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import com.imtcore.imtqml 1.0
import imtauthContractProposalsSdl 1.0
import imtauthgui 1.0
import imtguigql 1.0

/**
 * The contracts the users propose to the organizations over GraphQL.
 *
 * Every call sends one request and answers once by its callback; the requests do not wait for each other.
 * A command the server refuses (success false or an error message) answers null with the error text.
 */
ContractProposalsApiClient {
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
	function fetchMyProposals(request, callback) {
		var params = Gql.GqlObject("input")
		params.InsertField("text", request.text || "")
		params.InsertField("pendingOnly", request.pendingOnly === true)
		params.InsertField("offset", request.offset || 0)
		params.InsertField("count", request.count >= 0 ? request.count : root.__defaultCount)
		root.__send(ImtauthContractProposalsSdlCommandIds.s_getMyContractProposals, 0, params, root.__listCallback(callback),
					qsTr("Could not load your proposals"))
	}

	function proposeContract(tenantId, name, terms, message, callback) {
		var params = Gql.GqlObject("input")
		params.InsertField("tenantId", tenantId)
		params.InsertField("name", name)
		params.InsertField("terms", terms || "")
		params.InsertField("message", message || "")
		root.__send(ImtauthContractProposalsSdlCommandIds.s_proposeContract, 1, params, function(data, errorText) {
			callback(data ? {"proposalId": data.proposalId || ""} : null, errorText)
		}, qsTr("Could not send the proposal"))
	}

	function withdrawProposal(proposalId, callback) {
		var params = Gql.GqlObject("input")
		params.InsertField("proposalId", proposalId)
		root.__send(ImtauthContractProposalsSdlCommandIds.s_withdrawContractProposal, 1, params, root.__commandCallback(callback),
					qsTr("Could not withdraw the proposal"))
	}

	// The organization only when it is given
	function fetchProposal(proposalId, tenantId, callback) {
		var params = Gql.GqlObject("input")
		params.InsertField("proposalId", proposalId)
		if (tenantId)
			params.InsertField("tenantId", tenantId)
		root.__send(ImtauthContractProposalsSdlCommandIds.s_getContractProposal, 0, params, function(data, errorText) {
			callback(data ? {"proposal": data.proposal || null} : null, errorText)
		}, qsTr("Could not load the proposal"))
	}

	// --- An organization ---
	function fetchOrganizationProposals(tenantId, request, callback) {
		var params = Gql.GqlObject("input")
		params.InsertField("tenantId", tenantId)
		params.InsertField("text", request.text || "")
		params.InsertField("pendingOnly", request.pendingOnly === true)
		params.InsertField("offset", request.offset || 0)
		params.InsertField("count", request.count >= 0 ? request.count : root.__defaultCount)
		root.__send(ImtauthContractProposalsSdlCommandIds.s_getContractProposals, 0, params, root.__listCallback(callback),
					qsTr("Could not load the proposals"))
	}

	function acceptProposal(tenantId, proposalId, callback) {
		var params = Gql.GqlObject("input")
		params.InsertField("tenantId", tenantId)
		params.InsertField("proposalId", proposalId)
		root.__send(ImtauthContractProposalsSdlCommandIds.s_acceptContractProposal, 1, params, function(data, errorText) {
			callback(data ? {"contractId": data.contractId || ""} : null, errorText)
		}, qsTr("Could not accept the proposal"))
	}

	function declineProposal(tenantId, proposalId, reason, callback) {
		var params = Gql.GqlObject("input")
		params.InsertField("tenantId", tenantId)
		params.InsertField("proposalId", proposalId)
		params.InsertField("reason", reason || "")
		root.__send(ImtauthContractProposalsSdlCommandIds.s_declineContractProposal, 1, params, root.__commandCallback(callback),
					qsTr("Could not decline the proposal"))
	}

	// =========================================================================
	// Transport
	// =========================================================================

	function __listCallback(callback) {
		return function(data, errorText) {
			callback(data ? {"proposals": data.proposals || [], "totalCount": data.totalCount || 0} : null, errorText)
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
