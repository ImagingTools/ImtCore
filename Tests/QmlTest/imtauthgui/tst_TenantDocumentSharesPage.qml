// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import QtTest 1.12
import imtauthgui 1.0
import imtguigql 1.0
import imtqmltest 1.0

TestCase {
	id: testCase
	name: "TenantDocumentSharesPage"
	when: windowShown

	GqlBasedDocumentSharesApiClient {
		id: sharesClient
	}

	Component {
		id: pageComp
		TenantDocumentSharesPage {
			width: 1000
			height: 700
			apiClient: sharesClient
		}
	}

	// The requests of a command, parsed as the server parses them
	function commandInputs(commandId) {
		let result = []
		let requests = GqlTestTransport.requests()
		for (let i = 0; i < requests.length; i++) {
			let request = GqlTestTransport.parseRequest(requests[i].body)
			if (request.commandId === commandId)
				result.push(request.params.input)
		}
		return result
	}

	function init() {
		GqlTestTransport.reset()
	}

	function findItem(item, objectName) {
		if (item.objectName === objectName)
			return item
		for (let i = 0; i < item.children.length; ++i) {
			let found = findItem(item.children[i], objectName)
			if (found)
				return found
		}
		return null
	}

	// The requests for the shares, parsed as the server parses them
	function shareReads() {
		let result = []
		let requests = GqlTestTransport.requests()
		for (let i = 0; i < requests.length; i++) {
			let request = GqlTestTransport.parseRequest(requests[i].body)
			verify(request.parsed, "server-side parser rejected: " + requests[i].body)
			if (request.commandId === "GetOrganizationDocumentShares")
				result.push(request.params.input)
		}
		return result
	}

	function share(id, extra) {
		let result = {"id": id, "objectId": id + "-doc", "objectName": "Document " + id, "collectionId": "Devices",
			"ownerTenantName": "Alpha", "targetTenantName": "Beta", "accessLevel": "View", "status": "Active", "isEffective": true}
		for (let key in extra)
			result[key] = extra[key]
		return result
	}

	function answer(shares, totalCount) {
		return JSON.stringify({"data": {"GetOrganizationDocumentShares": {"shares": shares, "totalCount": totalCount}}})
	}

	function shares(prefix, count) {
		let result = []
		for (let i = 0; i < count; i++)
			result.push(share(prefix + i, {}))
		return result
	}

	function build(properties) {
		const page = createTemporaryObject(pageComp, testCase.parent, properties || {})
		verify(page !== null)
		return {
			page: page,
			incoming: findItem(page, "IncomingSharesList"),
			outgoing: findItem(page, "OutgoingSharesList")
		}
	}

	function test_bothListsReadTheFirstPortionWithTheContractTitles() {
		GqlTestTransport.queueResponse("GetOrganizationDocumentShares", answer([
			share("in1", {"contractId": "k1", "contractNumber": "K-1", "contractName": "Supply"}),
			share("in2", {"contractId": "k2"}),
			share("in3", {"contractId": "k3", "contractName": "Unnumbered"})], 3))
		GqlTestTransport.queueResponse("GetOrganizationDocumentShares", answer([share("out1", {"contractId": "k1", "contractNumber": "K-1"})], 120))
		const ctx = build()
		tryVerify(function() { return ctx.incoming.model.length === 3 && ctx.outgoing.model.length === 1 }, 3000, "Both lists are read")

		const reads = shareReads()
		compare(reads.length, 2)
		compare(reads[0].direction, "Incoming")
		compare(reads[1].direction, "Outgoing")
		for (let i = 0; i < reads.length; i++) {
			compare(Number(reads[i].offset), 0)
			compare(Number(reads[i].count), 50)
			compare(reads[i].text, "")
			compare(reads[i].contractId, "")
		}

		// The number and the name, or what of them the server knows; the ID of a contract no longer sharing
		compare(ctx.incoming.model[0].contractName, "K-1 Supply")
		compare(ctx.incoming.model[1].contractName, "k2")
		compare(ctx.incoming.model[2].contractName, "Unnumbered")
		compare(ctx.outgoing.model[0].contractName, "K-1")
		compare(ctx.incoming.model[0].objectName, "Document in1")
		compare(ctx.incoming.model[0].state, "Active")
	}

	function test_searchAndTheNextPortionAreReadFromTheServer() {
		GqlTestTransport.queueResponse("GetOrganizationDocumentShares", answer(shares("a", 50), 70))
		GqlTestTransport.queueResponse("GetOrganizationDocumentShares", answer([], 0))
		GqlTestTransport.queueResponse("GetOrganizationDocumentShares", answer(shares("b", 20), 70))
		GqlTestTransport.queueResponse("GetOrganizationDocumentShares", answer([share("p1", {})], 1))
		const ctx = build()
		tryVerify(function() { return ctx.incoming.model.length === 50 }, 3000)
		tryVerify(function() { return shareReads().length === 2 })

		ctx.incoming.loadMoreRequested()
		tryVerify(function() { return ctx.incoming.model.length === 70 }, 3000, "The next portion is added")
		let reads = shareReads()
		compare(reads[2].direction, "Incoming")
		compare(Number(reads[2].offset), 50)
		compare(Number(reads[2].count), 50)

		// A short portion was the last one
		ctx.incoming.loadMoreRequested()
		wait(50)
		compare(shareReads().length, 3)

		ctx.incoming.filterRequested("pump")
		tryVerify(function() { return ctx.incoming.model.length === 1 }, 3000, "The search replaces the rows")
		reads = shareReads()
		compare(reads.length, 4)
		compare(reads[3].direction, "Incoming")
		compare(reads[3].text, "pump")
		compare(Number(reads[3].offset), 0)
		compare(ctx.incoming.model[0].id, "p1")
	}

	function test_contractPageReadsTheSharesOfTheContract() {
		GqlTestTransport.queueResponse("GetOrganizationDocumentShares", answer([], 0))
		GqlTestTransport.queueResponse("GetOrganizationDocumentShares", answer([], 0))
		build({"contractId": "k7"})
		tryVerify(function() { return shareReads().length === 2 })

		const reads = shareReads()
		compare(reads[0].contractId, "k7")
		compare(reads[1].contractId, "k7")
	}

	function test_failedReadIsShownAndRetried() {
		GqlTestTransport.queueResponse("GetOrganizationDocumentShares", '{"errors":[{"message":"Access denied","extensions":{"type":"Warning"}}]}')
		GqlTestTransport.queueResponse("GetOrganizationDocumentShares", answer([], 0))
		GqlTestTransport.queueResponse("GetOrganizationDocumentShares", answer([share("in1", {})], 1))
		const ctx = build()
		tryVerify(function() { return ctx.incoming.errorMessage !== "" }, 3000, "The error is shown")
		verify(!ctx.incoming.initialLoading)
		compare(ctx.outgoing.errorMessage, "")

		ctx.incoming.retryRequested()
		tryVerify(function() { return ctx.incoming.model.length === 1 }, 3000, "The retry reads the list again")
		compare(ctx.incoming.errorMessage, "")
		compare(shareReads()[2].direction, "Incoming")
	}

	function test_aSuspendedDocumentOfAUserCanOnlyBeDeclined() {
		GqlTestTransport.queueResponse("GetOrganizationDocumentShares", answer([
			share("in1", {"ownerTenantName": "Olga", "status": "Suspended", "isEffective": false}),
			share("in2", {"status": "Active", "isEffective": false}),
			share("in3", {"status": "Declined", "isEffective": false})], 3))
		GqlTestTransport.queueResponse("GetOrganizationDocumentShares", answer([], 0))
		const ctx = build()
		tryVerify(function() { return ctx.incoming.model.length === 3 }, 3000)

		// Suspended is told as such, not as a share whose contract is not in force
		compare(ctx.incoming.model[0].state, "Suspended")
		compare(ctx.incoming.model[0].ownerTenantName, "Olga")
		compare(ctx.incoming.model[1].state, "Not in force")
		compare(ctx.incoming.model[2].state, "Declined")

		compare(ctx.page.shareActionIds(ctx.incoming.model[0], true), ["Decline"])
		compare(ctx.page.shareActionIds(ctx.incoming.model[1], true), ["Distribution", "Decline"])
		compare(ctx.page.shareActionIds(ctx.incoming.model[2], true), ["Accept"])
		compare(ctx.page.shareActionIds(ctx.incoming.model[0], false), ["Terms", "Revoke"])
		compare(ctx.page.shareActionName("Decline"), "Decline")

		// Declining it sends the status of the share
		ctx.page.menuRow = ctx.incoming.model[0]
		ctx.page.runShareAction("Decline")
		let statusRequest = null
		tryVerify(function() {
			let requests = GqlTestTransport.requests()
			for (let i = 0; i < requests.length; i++) {
				let request = GqlTestTransport.parseRequest(requests[i].body)
				if (request.commandId === "SetDocumentSharesStatus")
					statusRequest = request.params.input
			}
			return statusRequest !== null
		}, 3000, "The status is sent")
		compare(statusRequest.status, "Declined")
		compare(statusRequest.shareIds[0], "in1")
	}

	// An error stays until the next action: that one starts without it, and a change that was made leaves none
	function test_theErrorOfAChangeIsClearedByTheNextOne() {
		GqlTestTransport.queueResponse("GetOrganizationDocumentShares", answer([share("out1", {})], 1))
		GqlTestTransport.queueResponse("GetOrganizationDocumentShares", answer([], 0))
		const ctx = build()
		tryVerify(function() { return ctx.incoming.model.length === 1 }, 3000)

		GqlTestTransport.queueResponse("UpdateDocumentShares", JSON.stringify({"data": {"UpdateDocumentShares": {"success": false, "errorMessage": "Not the owner"}}}))
		ctx.page.updateShares(["out1"], "Edit", "", "")
		tryCompare(ctx.page, "errorText", "Not the owner", 3000)

		GqlTestTransport.queueResponse("UpdateDocumentShares", JSON.stringify({"data": {"UpdateDocumentShares": {"success": true}}}))
		GqlTestTransport.queueDelay("UpdateDocumentShares", 300)
		ctx.page.updateShares(["out1"], "View", "", "")
		compare(ctx.page.errorText, "", "A new change starts without the old error")
		tryVerify(function() { return commandInputs("UpdateDocumentShares").length === 2 }, 3000)
		wait(500)
		compare(ctx.page.errorText, "", "The change was made")
	}

	// Two changes in a row: each has its own request, a late answer of the first does not answer for the second
	function test_twoChangesInARowAreAnsweredEachByItsOwnRequest() {
		GqlTestTransport.queueResponse("GetOrganizationDocumentShares", answer([share("in1", {}), share("in2", {})], 2))
		GqlTestTransport.queueResponse("GetOrganizationDocumentShares", answer([], 0))
		const ctx = build()
		tryVerify(function() { return ctx.incoming.model.length === 2 }, 3000)

		// The first answers late and refuses, the second answers at once
		GqlTestTransport.queueResponse("SetDocumentSharesStatus", '{"errors":[{"message":"Share in1 is gone"}]}')
		GqlTestTransport.queueDelay("SetDocumentSharesStatus", 400)
		GqlTestTransport.queueResponse("SetDocumentSharesStatus", JSON.stringify({"data": {"SetDocumentSharesStatus": {"success": true}}}))
		ctx.page.setStatus(["in1"], "Declined")
		ctx.page.setStatus(["in2"], "Declined")

		let inputs = commandInputs("SetDocumentSharesStatus")
		compare(inputs.length, 2)
		compare(inputs[0].shareIds[0], "in1")
		compare(inputs[1].shareIds[0], "in2")

		// The refusal of the first is shown though the second answered before it
		tryCompare(ctx.page, "errorText", "Share in1 is gone", 3000)
	}

	// The decision for the contract is shown only once the server stored it
	function test_theContractDecisionIsShownWhenStored() {
		GqlTestTransport.queueResponse("GetOrganizationDocumentShares", answer([], 0))
		GqlTestTransport.queueResponse("GetOrganizationDocumentShares", answer([], 0))
		const ctx = build({"contractId": "k1"})

		GqlTestTransport.queueResponse("SetContractDocumentDistribution", JSON.stringify({"data": {"SetContractDocumentDistribution": {"success": false, "errorMessage": "Contract ended"}}}))
		ctx.page.setContractDistribution("AllMembers", [])
		tryCompare(ctx.page, "errorText", "Contract ended", 3000)
		compare(ctx.page.contractDistributionMode, "")

		GqlTestTransport.queueResponse("SetContractDocumentDistribution", JSON.stringify({"data": {"SetContractDocumentDistribution": {"success": true}}}))
		ctx.page.setContractDistribution("Groups", ["g1"])
		tryCompare(ctx.page, "contractDistributionMode", "Groups", 3000)
		compare(ctx.page.contractGroupIds, ["g1"])
		compare(ctx.page.errorText, "")
		compare(commandInputs("SetContractDocumentDistribution")[1].contractId, "k1")
	}

	// Without a client nothing is sent and a change does nothing
	function test_withoutAClientNothingIsSent() {
		const page = createTemporaryObject(pageComp, testCase.parent, {"apiClient": null})
		verify(page !== null)
		page.setStatus(["in1"], "Declined")
		page.openDocument({"collectionId": "Devices", "objectId": "d1"}, true)
		wait(100)
		compare(GqlTestTransport.requests().length, 0)
	}
}
