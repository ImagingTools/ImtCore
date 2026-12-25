// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import com.imtcore.imtqml 1.0
import imtauthContractsSdl 1.0
import imtauthContractCatalogsSdl 1.0
import imtauthTenantDirectorySdl 1.0
import imtauthgui 1.0
import imtguigql 1.0

/**
 * The contracts, their catalogs and the directory of the organizations over GraphQL.
 *
 * The answers are given to the views as the plain objects the server sent. The changes are sent
 * one after another: a command waits until the one before it is answered.
 */
ContractsApiClient {
	id: root

	property string permissionPath: ""

	contractCommandsControllerComp: Component {
		GqlBasedCommandsController {
			typeId: "Contract"
		}
	}

	directoryDataProvider: GqlBasedDirectoryDataProvider {
		permissionPath: root.permissionPath
	}

	// --- Contracts ---
	function fetchContractPage(tenantId, request, callback) {
		var sender = root.__createReadRequest(ImtauthContractsSdlCommandIds.s_getContracts, function(data, errorText) {
			callback(data ? {"contracts": data.contracts || [], "totalCount": data.totalCount || 0} : null, errorText)
		}, qsTr("Could not load contracts"))
		// Every field is sent: an optional number left out would go as 0
		if (sender)
			root.__send(sender, root.__getContractsInputComp, {"tenantId": tenantId, "text": request.text || "",
						"myGroupsOnly": request.myGroupsOnly === true, "sentOnly": request.sentOnly === true,
						"excludedContractId": request.excludedContractId || "", "counterpartyId": request.counterpartyId || "",
						"offset": request.offset || 0, "count": request.count || 1})
	}

	// A page of no contracts: the server sends the groups only
	function fetchReceivedGroups(tenantId, callback) {
		var sender = root.__createReadRequest(ImtauthContractsSdlCommandIds.s_getContracts, function(data, errorText) {
			callback(data ? (data.receivedGroupIds || []) : null, errorText)
		}, qsTr("Could not load the groups"))
		if (sender)
			root.__send(sender, root.__getContractsInputComp, {"tenantId": tenantId, "text": "", "myGroupsOnly": false, "sentOnly": false,
						"excludedContractId": "", "offset": 0, "count": 0})
	}

	function __createReadRequest(command, callback, failureText) {
		var sender = root.__readRequestComp.createObject(root, {"gqlCommandId": command, "callback": callback, "failureText": failureText})
		if (!sender)
			callback(null, failureText)
		return sender
	}

	property Component __readRequestComp: Component {
		GqlSdlRequestSender {
			id: readSender
			permissionPath: root.permissionPath
			property var callback: null
			property string failureText: ""

			function complete(data, errorText) {
				var done = readSender.callback
				if (!done)
					return
				readSender.callback = null
				readSender.destroy()
				done(data, errorText)
			}

			function onResult(data) {
				if (!data || data.errorMessage) {
					readSender.complete(null, data && data.errorMessage ? data.errorMessage : readSender.failureText)
					return
				}
				readSender.complete(data, "")
			}

			function onError(message, type) {
				readSender.complete(null, message || readSender.failureText)
			}

			onFinished: {
				if (status < 0)
					readSender.complete(null, readSender.failureText)
			}
		}
	}

	function fetchContract(tenantId, contractId, callback) {
		var sender = root.__createReadRequest(ImtauthContractsSdlCommandIds.s_getContract, callback, qsTr("Could not load contract"))
		if (sender)
			root.__send(sender, root.__contractIdInputComp, {"tenantId": tenantId, "contractId": contractId})
	}

	function fetchEvents(tenantId, contractId, request, callback) {
		var params = Gql.GqlObject("input")
		params.InsertField("tenantId", tenantId)
		params.InsertField("contractId", contractId)
		var eventTypes = request.eventTypes || []
		if (eventTypes.length > 0)
			params.InsertField("eventTypes", eventTypes)
		params.InsertField("offset", request.offset || 0)
		params.InsertField("count", request.count || 50)
		root.__sendParams(ImtauthContractsSdlCommandIds.s_getContractEvents, 0, params, function(data, errorText) {
			callback(data ? {"events": data.events || [], "totalCount": data.totalCount || 0} : null, errorText)
		}, qsTr("Could not load contract journal"))
	}

	function fetchPartyCandidatePage(tenantId, request, callback) {
		var sender = root.__createReadRequest(ImtauthContractsSdlCommandIds.s_getContractPartyCandidates, function(data, errorText) {
			callback(data ? {"candidates": data.candidates || [], "totalCount": data.totalCount || 0} : null, errorText)
		}, qsTr("Could not load the organizations"))
		// Every field is sent: an optional number left out would go as 0
		if (sender)
			root.__send(sender, root.__getCandidatesInputComp, {"tenantId": tenantId, "text": request.text || "",
						"excludedTenantIds": request.excludedTenantIds || [], "offset": request.offset || 0,
						"count": request.count >= 0 ? request.count : 1})
	}

	function fetchCounterpartyPage(tenantId, request, callback) {
		var sender = root.__createReadRequest(ImtauthContractsSdlCommandIds.s_getCounterparties, function(data, errorText) {
			callback(data ? {"counterparties": data.counterparties || [], "totalCount": data.totalCount || 0} : null, errorText)
		}, qsTr("Could not load the counterparties"))
		// Every field is sent: an optional number left out would go as 0
		if (sender)
			root.__send(sender, root.__getCounterpartiesInputComp, {"tenantId": tenantId, "text": request.text || "",
						"activeOnly": request.activeOnly === true, "offset": request.offset || 0,
						"count": request.count >= 0 ? request.count : 1})
	}

	function createContract(tenantId, draft) {
		root.__enqueue(ImtauthContractsSdlCommandIds.s_createContract, "contract", root.__createContractInputComp,
					   {"tenantId": tenantId, "draft": root.__draftInput(draft)})
	}

	function updateContract(tenantId, contractId, revision, draft) {
		root.__enqueue(ImtauthContractsSdlCommandIds.s_updateContract, "contract", root.__updateContractInputComp,
					   {"tenantId": tenantId, "contractId": contractId, "revision": revision, "draft": root.__draftInput(draft)})
	}

	function addPartyByCode(tenantId, contractId, revision, connectionCode, roleId) {
		root.__enqueue(ImtauthContractsSdlCommandIds.s_addContractPartyByCode, "contract", root.__addPartyByCodeInputComp,
					   {"tenantId": tenantId, "contractId": contractId, "revision": revision, "connectionCode": connectionCode, "roleId": roleId || ""})
	}

	function runCommand(command, tenantId, contractId, revision, comment) {
		root.__enqueue(command, "contract", root.__commandInputComp,
					   {"tenantId": tenantId, "contractId": contractId, "revision": revision, "comment": comment || ""})
	}

	function signContract(tenantId, contractId, revision, position) {
		root.__enqueue(ImtauthContractsSdlCommandIds.s_signContract, "contract", root.__signInputComp,
					   {"tenantId": tenantId, "contractId": contractId, "revision": revision, "position": position || ""})
	}

	function giveNotice(tenantId, contractId, reason, isImmediate) {
		root.__enqueue(ImtauthContractsSdlCommandIds.s_giveContractNotice, "contract", root.__noticeInputComp,
					   {"tenantId": tenantId, "contractId": contractId, "reason": reason || "", "isImmediate": isImmediate === true})
	}

	function givePermissions(tenantId, contractId, granteeTenantId, permissionIds, validUntil, comment, templateRoleId) {
		root.__enqueue(ImtauthContractsSdlCommandIds.s_giveContractPermissions, "contract", root.__giveInputComp,
					   {"tenantId": tenantId, "contractId": contractId, "granteeTenantId": granteeTenantId, "templateRoleId": templateRoleId || "",
						"permissionIds": templateRoleId ? [] : permissionIds, "validUntil": validUntil || "", "comment": comment || ""})
	}

	function fetchAllocationTargets(tenantId, templateRoleId, filter, offset, count) {
		root.__send(root.__getAllocationTargetsRequest, root.__allocationTargetsInputComp,
					{"tenantId": tenantId, "templateRoleId": templateRoleId || "", "filter": root.__targetFilter(filter), "offset": offset || 0, "count": count || 0})
	}

	function givePermissionsToMany(tenantId, templateRoleId, targets) {
		root.__enqueue(ImtauthContractsSdlCommandIds.s_giveContractPermissionsToMany, "allocations", root.__giveToManyInputComp,
					   {"tenantId": tenantId, "templateRoleId": templateRoleId, "targets": targets})
	}

	function givePermissionsToAllMatching(tenantId, templateRoleId, filter) {
		root.__enqueue(ImtauthContractsSdlCommandIds.s_giveContractPermissionsToMany, "allocations", root.__giveToManyInputComp,
					   {"tenantId": tenantId, "templateRoleId": templateRoleId, "allMatching": true, "filter": root.__targetFilter(filter)})
	}

	function __targetFilter(filter) {
		return {"text": filter ? (filter.text || "") : "", "onlyNotGiven": filter ? filter.onlyNotGiven === true : false}
	}

	function withdrawPermissions(tenantId, contractId, allocationId) {
		root.__enqueue(ImtauthContractsSdlCommandIds.s_withdrawContractPermissions, "contract", root.__withdrawInputComp,
					   {"tenantId": tenantId, "contractId": contractId, "allocationId": allocationId})
	}

	function addAttachment(tenantId, contractId, fileName, mimeType, data, replacesAttachmentId, isInternal) {
		root.__enqueue(ImtauthContractsSdlCommandIds.s_addContractAttachment, "contract", root.__attachmentInputComp,
					   {"tenantId": tenantId, "contractId": contractId, "fileName": fileName, "mimeType": mimeType || "", "data": data,
						"replacesAttachmentId": replacesAttachmentId || "", "isInternal": isInternal === true})
	}

	function fetchAttachment(tenantId, contractId, attachmentId, callback) {
		var sender = root.__createReadRequest(ImtauthContractsSdlCommandIds.s_getContractAttachment, callback, qsTr("Could not load attachment"))
		if (sender)
			root.__send(sender, root.__getAttachmentInputComp, {"tenantId": tenantId, "contractId": contractId, "attachmentId": attachmentId})
	}

	function fetchGrantablePermissions(tenantId, callback) {
		var sender = root.__createReadRequest(ImtauthContractsSdlCommandIds.s_getContractGrantablePermissions, callback, qsTr("Could not load the permissions"))
		if (sender)
			root.__send(sender, root.__contractTenantInputComp, {"tenantId": tenantId})
	}

	function setPrivateInfo(tenantId, contractId, info) {
		// Use explicit parameters so the generated SDL defaults do not overwrite omitted fields.
		var params = Gql.GqlObject("input")
		params.InsertField("tenantId", tenantId)
		params.InsertField("contractId", contractId)
		if (info.internalNumber !== undefined)
			params.InsertField("internalNumber", info.internalNumber)
		if (info.responsibleUserId !== undefined)
			params.InsertField("responsibleUserId", info.responsibleUserId)
		if (info.notes !== undefined)
			params.InsertField("notes", info.notes)
		if (info.reminderDays !== undefined)
			params.InsertField("reminderDays", info.reminderDays)
		root.__queueCommand({"command": ImtauthContractsSdlCommandIds.s_setContractPrivateInfo, "kind": "contract", "params": params})
	}

	function setAllocationGroups(tenantId, contractId, allocationId, groupIds) {
		root.setReceivedGroups(tenantId, contractId, allocationId, false, groupIds)
	}

	function setReceivedGroups(tenantId, contractId, allocationId, inherit, groupIds) {
		root.__enqueue(ImtauthContractsSdlCommandIds.s_setContractAllocationGroups, "contract", root.__allocationGroupsInputComp,
					   {"tenantId": tenantId, "contractId": contractId || "", "allocationId": allocationId || "", "inherit": inherit === true,
						"groupIds": groupIds || []})
	}

	// --- The users of the groups of an internal contract ---
	// One sender per request: both its input and result belong to its own page.
	function fetchContractMembers(tenantId, contractId, offset, count, callback) {
		var sender = root.__createReadRequest(ImtauthContractsSdlCommandIds.s_getContractMembers, callback, qsTr("Could not load contract members"))
		if (!sender)
			return
		var params = Gql.GqlObject("input")
		params.InsertField("tenantId", tenantId)
		params.InsertField("contractId", contractId)
		params.InsertField("offset", offset || 0)
		params.InsertField("count", count || 50)
		sender.inputParams = params
		sender.send()
	}

	function fetchMemberContracts(tenantId) {
		root.__send(root.__getMemberContractsRequest, root.__contractTenantInputComp, {"tenantId": tenantId})
	}

	function answerContract(tenantId, contractId, revision, isAccepted, comment) {
		root.__enqueue(ImtauthContractsSdlCommandIds.s_answerContract, "contract", root.__answerInputComp,
					   {"tenantId": tenantId, "contractId": contractId, "revision": revision, "isAccepted": isAccepted === true, "comment": comment || ""})
	}

	// --- The users of the list of a contract with people ---
	// The optional fields go only when they are given: an empty answer state is no state, an absent acceptance follows the contract
	function fetchContractAudience(tenantId, contractId, request, callback) {
		var params = Gql.GqlObject("input")
		params.InsertField("tenantId", tenantId)
		params.InsertField("contractId", contractId)
		params.InsertField("text", request.text || "")
		if (request.state)
			params.InsertField("state", request.state)
		params.InsertField("offset", request.offset || 0)
		params.InsertField("count", request.count || 50)
		root.__sendParams(ImtauthContractsSdlCommandIds.s_getContractAudience, 0, params, function(data, errorText) {
			callback(data ? {"users": data.users || [], "totalCount": data.totalCount || 0, "audienceCount": data.audienceCount || 0,
							 "acceptedCount": data.acceptedCount || 0, "declinedCount": data.declinedCount || 0} : null, errorText)
		}, qsTr("Could not load the users of the contract"))
	}

	function fetchContractAudienceCandidates(tenantId, contractId, request, callback) {
		var params = Gql.GqlObject("input")
		params.InsertField("tenantId", tenantId)
		params.InsertField("contractId", contractId)
		params.InsertField("text", request.text || "")
		params.InsertField("offset", request.offset || 0)
		params.InsertField("count", request.count || 20)
		root.__sendParams(ImtauthContractsSdlCommandIds.s_getContractAudienceCandidates, 0, params, function(data, errorText) {
			callback(data ? {"candidates": data.candidates || [], "totalCount": data.totalCount || 0} : null, errorText)
		}, qsTr("Could not load the users"))
	}

	function addContractAudience(tenantId, contractId, change, callback) {
		var params = Gql.GqlObject("input")
		params.InsertField("tenantId", tenantId)
		params.InsertField("contractId", contractId)
		if (change.allCreatedUsers === true)
			params.InsertField("allCreatedUsers", true)
		else
			params.InsertField("userIds", change.userIds || [])
		if (change.acceptanceRequired === 0 || change.acceptanceRequired === 1)
			params.InsertField("acceptanceRequired", change.acceptanceRequired === 1)
		root.__sendParams(ImtauthContractsSdlCommandIds.s_addContractAudience, 1, params, root.__audienceChangeCallback(callback),
						  qsTr("Could not add the users"))
	}

	function importContractAudience(tenantId, contractId, text, acceptanceRequired, callback) {
		var params = Gql.GqlObject("input")
		params.InsertField("tenantId", tenantId)
		params.InsertField("contractId", contractId)
		params.InsertField("text", text || "")
		if (acceptanceRequired === 0 || acceptanceRequired === 1)
			params.InsertField("acceptanceRequired", acceptanceRequired === 1)
		root.__sendParams(ImtauthContractsSdlCommandIds.s_importContractAudience, 1, params, root.__audienceChangeCallback(callback),
						  qsTr("Could not add the users"))
	}

	function removeContractAudience(tenantId, contractId, userIds, callback) {
		var params = Gql.GqlObject("input")
		params.InsertField("tenantId", tenantId)
		params.InsertField("contractId", contractId)
		params.InsertField("userIds", userIds || [])
		root.__sendParams(ImtauthContractsSdlCommandIds.s_removeContractAudience, 1, params, root.__audienceChangeCallback(callback),
						  qsTr("Could not remove the users"))
	}

	// --- The contracts of the signed in user, from every organization ---
	function fetchMyContracts(request, callback) {
		var params = Gql.GqlObject("input")
		params.InsertField("text", request.text || "")
		if (request.state)
			params.InsertField("state", request.state)
		params.InsertField("offset", request.offset || 0)
		params.InsertField("count", request.count >= 0 ? request.count : 50)
		root.__sendParams(ImtauthContractsSdlCommandIds.s_getMyContracts, 0, params, function(data, errorText) {
			callback(data ? {"contracts": data.contracts || [], "totalCount": data.totalCount || 0,
							 "unansweredCount": data.unansweredCount || 0} : null, errorText)
		}, qsTr("Could not load your contracts"))
	}

	function fetchMyContract(contractId, callback) {
		var params = Gql.GqlObject("input")
		params.InsertField("contractId", contractId)
		root.__sendParams(ImtauthContractsSdlCommandIds.s_getMyContract, 0, params, function(data, errorText) {
			callback(data && data.contract ? {"contract": data.contract, "myContract": data.myContract || null} : null,
					 data && !data.contract ? qsTr("Could not load the contract") : errorText)
		}, qsTr("Could not load the contract"))
	}

	function answerMyContract(contractId, revision, isAccepted, comment, callback) {
		var params = Gql.GqlObject("input")
		params.InsertField("contractId", contractId)
		params.InsertField("revision", revision)
		params.InsertField("isAccepted", isAccepted === true)
		params.InsertField("comment", comment || "")
		root.__sendParams(ImtauthContractsSdlCommandIds.s_answerMyContract, 1, params, function(data, errorText) {
			if (data)
				root.myContractAnswered(contractId, isAccepted === true)
			callback(data ? {"revision": data.revision} : null, errorText)
		}, qsTr("Could not send the answer"))
	}

	function __audienceChangeCallback(callback) {
		return function(data, errorText) {
			if (data && data.success === false) {
				callback(null, data.errorMessage || errorText)
				return
			}
			callback(data ? {"addedCount": data.addedCount || 0, "alreadyCount": data.alreadyCount || 0, "removedCount": data.removedCount || 0,
							 "notFound": data.notFound || []} : null, errorText)
		}
	}

	// One sender per request, a query (0) or a mutation (1): its answer goes to its own callback
	function __sendParams(command, requestType, params, callback, failureText) {
		var sender = root.__readRequestComp.createObject(root, {"gqlCommandId": command, "requestType": requestType, "callback": callback,
																 "failureText": failureText})
		if (!sender) {
			callback(null, failureText)
			return
		}
		sender.inputParams = params
		sender.send()
	}

	// --- Catalogs ---
	function fetchPartyRoles(tenantId, includeArchived) {
		root.__send(root.__getRolesRequest, root.__catalogInputComp, {"tenantId": tenantId, "includeArchived": includeArchived === true})
	}

	function fetchGrantableRoles(tenantId) {
		root.__send(root.__getGrantableRolesRequest, root.__catalogInputComp, {"tenantId": tenantId, "includeArchived": false})
	}

	function savePartyRole(tenantId, role, requestId) {
		root.__enqueue(ImtauthContractCatalogsSdlCommandIds.s_savePartyRole, "PartyRoles", root.__saveRoleInputComp,
					   {"tenantId": tenantId, "role": role}, requestId)
	}

	function setPartyRoleArchived(tenantId, roleId, isArchived, requestId) {
		root.__enqueue(ImtauthContractCatalogsSdlCommandIds.s_setPartyRoleArchived, "PartyRoles", root.__archiveInputComp,
					   {"tenantId": tenantId, "itemId": roleId, "isArchived": isArchived === true}, requestId)
	}

	function fetchContractTypes(tenantId, includeArchived) {
		root.__send(root.__getTypesRequest, root.__catalogInputComp, {"tenantId": tenantId, "includeArchived": includeArchived === true})
	}

	function saveContractType(tenantId, contractType, requestId) {
		root.__enqueue(ImtauthContractCatalogsSdlCommandIds.s_saveContractType, "ContractTypes", root.__saveTypeInputComp,
					   {"tenantId": tenantId, "contractType": contractType}, requestId)
	}

	function setContractTypeArchived(tenantId, typeId, isArchived, requestId) {
		root.__enqueue(ImtauthContractCatalogsSdlCommandIds.s_setContractTypeArchived, "ContractTypes", root.__archiveInputComp,
					   {"tenantId": tenantId, "itemId": typeId, "isArchived": isArchived === true}, requestId)
	}

	// --- Directory ---
	function fetchDirectoryProfile(tenantId) {
		root.__send(root.__getProfileRequest, root.__getProfileInputComp, {"tenantId": tenantId})
	}

	function setDirectoryProfile(tenantId, profile) {
		root.__enqueue(ImtauthTenantDirectorySdlCommandIds.s_setDirectoryProfile, "Directory", root.__setProfileInputComp,
					   {"tenantId": tenantId, "profile": profile})
	}

	// =========================================================================
	// Transport
	// =========================================================================

	// The enums of the draft are always sent: an empty value is not one of them
	function __draftInput(draft) {
		var input = {}
		for (var key in draft)
			input[key] = draft[key]
		var references = input.references || []
		for (var i = 0; i < references.length; i++) {
			if (!references[i].referenceType || references[i].referenceType === "")
				references[i].referenceType = ContractReferenceTypeEnum.s_related
		}
		var parties = input.parties || []
		for (var j = 0; j < parties.length; j++) {
			if (!parties[j].kind || parties[j].kind === "")
				parties[j].kind = ContractPartyKindEnum.s_organization
		}
		return input
	}

	// A new input object for each request: no field of an earlier one is sent again
	function __createInput(inputComp, values) {
		var input = inputComp.createObject(root)
		input.fromObject(values)
		return input
	}

	function __send(sender, inputComp, values) {
		var input = root.__createInput(inputComp, values)
		sender.send(input)
		input.destroy()
	}

	property var __queue: []
	property string __runningCommand: ""
	property string __runningKind: ""
	property int __runningRequestId: 0
	property string __lastCommandError: ""

	function __enqueue(command, kind, inputComp, values, requestId) {
		root.__queueCommand({"command": command, "kind": kind, "input": root.__createInput(inputComp, values), "requestId": requestId || 0})
	}

	function __queueCommand(request) {
		root.__queue.push(request)
		if (root.__runningCommand === "")
			root.__sendNextCommand()
	}

	function __sendNextCommand() {
		if (root.__queue.length === 0) {
			root.__runningCommand = ""
			root.__runningKind = ""
			root.__runningRequestId = 0
			return
		}
		var next = root.__queue.shift()
		root.__runningCommand = next.command
		root.__runningKind = next.kind
		root.__runningRequestId = next.requestId || 0
		root.__lastCommandError = ""
		root.__commandRequest.gqlCommandId = next.command
		// A request that cannot be sent fails through onError
		if (next.input) {
			root.__commandRequest.send(next.input)
			next.input.destroy()
		}
		else {
			root.__commandRequest.inputParams = next.params
			root.__commandRequest.send()
		}
	}

	function __finishCommand(success, itemId, revision, errorMessage) {
		var command = root.__runningCommand
		var kind = root.__runningKind
		var requestId = root.__runningRequestId
		var failureText = errorMessage !== "" ? errorMessage : qsTr("The request failed")
		if (!success) {
			root.commandFailed(command, failureText)
		}
		else if (kind === "contract") {
			root.commandSucceeded(command, itemId, revision)
		}
		else if (kind === "allocations") {
			root.permissionsGivenToMany(root.__lastResults)
		}
		else if (kind === "Directory") {
			root.directoryProfileSaved()
		}
		else {
			root.catalogItemSaved(kind, itemId)
		}
		if (requestId > 0)
			root.catalogRequestFinished(requestId, success ? itemId : "", success ? "" : failureText)
		root.__sendNextCommand()
	}

	property var __lastResults: []

	property GqlSdlRequestSender __commandRequest: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		requestType: 1

		function onResult(data) {
			if (!data) {
				root.__finishCommand(false, "", 0, qsTr("The server returned no data. Please try again."))
				return
			}
			var errorMessage = data.errorMessage || ""
			if (data.success === false || errorMessage !== "") {
				root.__finishCommand(false, "", 0, errorMessage)
				return
			}
			root.__lastResults = data.results || []
			if (root.__runningKind === "PartyRoles")
				root.templateSyncResult = {"changedAllocationCount": data.changedAllocationCount || 0,
										   "failedAllocationMessages": data.failedAllocationMessages || []}
			var itemId = data.contractId || data.itemId || ""
			root.__finishCommand(true, itemId, data.revision || 0, "")
		}

		// The failure ends with finished(-1), whatever reported it
		function onError(message, type) {
			root.__lastCommandError = message || ""
			finished(-1)
		}

		onFinished: {
			if (status < 0 && root.__runningCommand !== "")
				root.__finishCommand(false, "", 0, root.__lastCommandError)
		}
	}

	function __readFailed(message) {
		if (message && message !== "")
			root.requestFailed(message)
	}

	property GqlSdlRequestSender __getAllocationTargetsRequest: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		gqlCommandId: ImtauthContractsSdlCommandIds.s_getContractAllocationTargets

		function onResult(data) {
			if (!data || (data.errorMessage && data.errorMessage !== "")) {
				root.__readFailed(data ? data.errorMessage : qsTr("The server returned no data. Please try again."))
				return
			}
			root.allocationTargets = data.targets || []
			root.allocationTargetsTotalCount = data.totalCount || 0
			root.allocationTargetsNotGivenCount = data.notGivenCount || 0
			root.allocationTargetsReceived()
		}

		function onError(message, type) {
			root.__readFailed(message)
		}
	}

	property GqlSdlRequestSender __getMemberContractsRequest: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		gqlCommandId: ImtauthContractsSdlCommandIds.s_getMemberContracts

		function onResult(data) {
			if (!data || (data.errorMessage && data.errorMessage !== "")) {
				root.__readFailed(data ? data.errorMessage : qsTr("The server returned no data. Please try again."))
				return
			}
			root.memberContracts = data.contracts || []
			root.memberContractsReceived()
		}

		function onError(message, type) {
			root.__readFailed(message)
		}
	}

	property GqlSdlRequestSender __getRolesRequest: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		gqlCommandId: ImtauthContractCatalogsSdlCommandIds.s_getPartyRoles

		function onResult(data) {
			if (!data || (data.errorMessage && data.errorMessage !== "")) {
				root.__readFailed(data ? data.errorMessage : qsTr("The server returned no data. Please try again."))
				return
			}
			root.partyRoles = data.roles || []
			root.partyRolesReceived()
		}

		function onError(message, type) {
			root.__readFailed(message)
		}
	}

	property GqlSdlRequestSender __getGrantableRolesRequest: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		gqlCommandId: ImtauthContractCatalogsSdlCommandIds.s_getPartyRoleGrantableRoles

		// A failure ends the reading even without a message: the page waiting for the roles shows it
		function onResult(data) {
			if (!data || (data.errorMessage && data.errorMessage !== "")) {
				root.grantableRolesFailed(data ? data.errorMessage : qsTr("The server returned no data. Please try again."))
				return
			}
			root.grantableRoles = data.roles || []
			root.grantableRolesReceived()
		}

		function onError(message, type) {
			root.grantableRolesFailed(message || "")
		}
	}

	property GqlSdlRequestSender __getTypesRequest: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		gqlCommandId: ImtauthContractCatalogsSdlCommandIds.s_getContractTypes

		function onResult(data) {
			if (!data || (data.errorMessage && data.errorMessage !== "")) {
				root.__readFailed(data ? data.errorMessage : qsTr("The server returned no data. Please try again."))
				return
			}
			root.contractTypes = data.types || []
			root.contractTypesReceived()
		}

		function onError(message, type) {
			root.__readFailed(message)
		}
	}

	property GqlSdlRequestSender __getProfileRequest: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		gqlCommandId: ImtauthTenantDirectorySdlCommandIds.s_getDirectoryProfile

		function onResult(data) {
			if (!data || (data.errorMessage && data.errorMessage !== "")) {
				root.directoryProfileReadFailed(data ? data.errorMessage : qsTr("The server returned no data. Please try again."))
				return
			}
			root.directoryProfile = data.profile || null
			root.directoryProfileReceived()
		}

		function onError(message, type) {
			root.directoryProfileReadFailed(message)
		}
	}

	property SubscriptionClient __contractSubscription: SubscriptionClient {
		gqlCommandId: ImtauthContractsSdlCommandIds.s_onContractNotification

		function getHeaders() { return {} }

		onMessageReceived: {
			if (!data)
				return
			root.contractNotified(data.containsKey("contractId") ? data.getData("contractId") : "",
								 data.containsKey("tenantId") ? data.getData("tenantId") : "",
								 data.containsKey("sourceUserId") ? data.getData("sourceUserId") : "",
								 data.containsKey("sourceUserName") ? data.getData("sourceUserName") : "")
		}

		onRefreshRequired: {
			root.contractNotified("", "", "", "")
		}
	}

	// --- Inputs ---
	property Component __contractTenantInputComp: Component { ContractTenantInput {} }
	property Component __getContractsInputComp: Component { GetContractsInput {} }
	property Component __getCandidatesInputComp: Component { GetContractPartyCandidatesInput {} }
	property Component __getCounterpartiesInputComp: Component { GetCounterpartiesInput {} }
	property Component __contractIdInputComp: Component { ContractIdInput {} }
	property Component __createContractInputComp: Component { CreateContractInput {} }
	property Component __updateContractInputComp: Component { UpdateContractInput {} }
	property Component __addPartyByCodeInputComp: Component { AddContractPartyByCodeInput {} }
	property Component __commandInputComp: Component { ContractCommandInput {} }
	property Component __answerInputComp: Component { AnswerContractInput {} }
	property Component __signInputComp: Component { SignContractInput {} }
	property Component __noticeInputComp: Component { GiveContractNoticeInput {} }
	property Component __giveInputComp: Component { GiveContractPermissionsInput {} }
	property Component __giveToManyInputComp: Component { GiveContractPermissionsToManyInput {} }
	property Component __allocationTargetsInputComp: Component { GetContractAllocationTargetsInput {} }
	property Component __withdrawInputComp: Component { WithdrawContractPermissionsInput {} }
	property Component __attachmentInputComp: Component { AddContractAttachmentInput {} }
	property Component __getAttachmentInputComp: Component { GetContractAttachmentInput {} }
	property Component __allocationGroupsInputComp: Component { SetContractAllocationGroupsInput {} }
	property Component __catalogInputComp: Component { ContractCatalogInput {} }
	property Component __saveRoleInputComp: Component { SavePartyRoleInput {} }
	property Component __saveTypeInputComp: Component { SaveContractTypeInput {} }
	property Component __archiveInputComp: Component { SetCatalogItemArchivedInput {} }
	property Component __getProfileInputComp: Component { GetDirectoryProfileInput {} }
	property Component __setProfileInputComp: Component { SetDirectoryProfileInput {} }
}
