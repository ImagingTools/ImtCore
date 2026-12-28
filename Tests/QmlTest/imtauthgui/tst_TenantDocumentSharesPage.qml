// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import QtTest 1.12
import imtauthgui 1.0
import imtqmltest 1.0
import Acf 1.0
import imtcontrols 1.0

TestCase {
	id: testCase
	name: "TenantDocumentSharesPage"
	when: windowShown

	Component {
		id: pageComp
		TenantDocumentSharesPage {
			width: 1000
			height: 700
		}
	}

	Component {
		id: dialogViewComp

		DialogManagerView {
			width: 1000
			height: 800
		}
	}

	Component {
		id: dialogDecoratorComp

		DialogDecorator {}
	}

	Component {
		id: buttonDecoratorComp

		ButtonDecorator {}
	}

	Component {
		id: textEditDecoratorComp

		Item {
			z: -1
		}
	}

	// The styles a dialog test replaced, given back when its dialogs are closed
	property var previousStyle: null

	function init() {
		GqlTestTransport.reset()
	}

	function cleanup() {
		while (ModalDialogManager.count > 0)
			ModalDialogManager.closeDialog()
		if (testCase.previousStyle) {
			// The closed dialogs are destroyed later; their inputs must not lose their decorators before
			wait(50)
			Style.dialogDecorator = testCase.previousStyle.dialogDecorator
			Style.buttonDecorator = testCase.previousStyle.buttonDecorator
			Style.textEditDecorator = testCase.previousStyle.textEditDecorator
			testCase.previousStyle = null
		}
	}

	function useDialogs() {
		testCase.previousStyle = {"dialogDecorator": Style.dialogDecorator, "buttonDecorator": Style.buttonDecorator,
			"textEditDecorator": Style.textEditDecorator}
		Style.dialogDecorator = dialogDecoratorComp
		Style.buttonDecorator = buttonDecoratorComp
		Style.textEditDecorator = textEditDecoratorComp
		createTemporaryObject(dialogViewComp, testCase.parent)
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

		// The number and the name, or what of them the server knows; not the ID of a contract no longer sharing
		compare(ctx.incoming.model[0].contractName, "K-1 Supply")
		compare(ctx.incoming.model[1].contractName, "Ended or not available")
		compare(ctx.incoming.model[2].contractName, "Unnumbered")
		compare(ctx.outgoing.model[0].contractName, "K-1")
		compare(ctx.incoming.model[0].objectName, "Document in1")
		compare(ctx.incoming.model[0].state, "Active")
	}

	// A user receives nothing in the personal space: only what it gave is read and shown
	function test_personalSpaceReadsAndShowsOnlyTheGivenDocuments() {
		GqlTestTransport.queueResponse("GetOrganizationDocumentShares", answer([share("out1", {"contractId": "k1"})], 1))
		const ctx = build({"isPersonal": true})
		tryVerify(function() { return ctx.outgoing.model.length === 1 }, 3000, "The given documents are read")
		wait(50)

		const reads = shareReads()
		compare(reads.length, 1)
		compare(reads[0].direction, "Outgoing")
		verify(ctx.outgoing.visible)
		verify(!ctx.incoming.visible)
		compare(ctx.page.showIncoming, false)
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

	// Shown again, and told of a change of the shares, the page reads both lists again; other notifications read nothing
	function test_theListsAreReadAgainWhenShownAgainAndOnAChangeOfTheShares() {
		GqlTestTransport.queueResponse("GetOrganizationDocumentShares", answer([share("in1", {"status": "Suspended"})], 1))
		GqlTestTransport.queueResponse("GetOrganizationDocumentShares", answer([], 0))
		const ctx = build()
		tryVerify(function() { return ctx.incoming.model.length === 1 }, 3000)
		tryCompare(shareReads(), "length", 2)

		GqlTestTransport.queueResponse("GetOrganizationDocumentShares", answer([share("in1", {"status": "Active"})], 1))
		GqlTestTransport.queueResponse("GetOrganizationDocumentShares", answer([], 0))
		ctx.page.visible = false
		ctx.page.visible = true
		tryVerify(function() { return ctx.incoming.model.length === 1 && ctx.incoming.model[0].state === "Active" }, 3000, "Read again when shown")
		compare(shareReads().length, 4)

		Events.sendEvent("NotificationsReceived", [{"typeId": "imtauth.UserConnectionRequested", "subjectTypeId": "UserConnectionRequest"}])
		wait(50)
		compare(shareReads().length, 4)

		GqlTestTransport.queueResponse("GetOrganizationDocumentShares", answer([share("in1", {"status": "Declined", "isEffective": false})], 1))
		GqlTestTransport.queueResponse("GetOrganizationDocumentShares", answer([], 0))
		Events.sendEvent("NotificationsReceived", [{"typeId": "imtauth.ContractDocumentSharesRevoked", "subjectTypeId": "TenantContract"},
			{"typeId": "imtauth.ContractAudienceRemoved", "subjectTypeId": "UserContract"}])
		tryVerify(function() { return ctx.incoming.model.length === 1 && ctx.incoming.model[0].state === "Declined" }, 3000, "Read again on a change")
		compare(shareReads().length, 6)
	}

	// Changing the access does not take away the note or the validity the dialog left as they are
	function test_theTermsNotChangedStayWithEachShare() {
		GqlTestTransport.queueResponse("GetOrganizationDocumentShares", answer([], 0))
		GqlTestTransport.queueResponse("GetOrganizationDocumentShares", answer([
			share("o1", {"validUntil": "2027-01-31T12:00:00.000Z", "message": "For Alpha"}),
			share("o2", {"accessLevel": "Edit", "message": "For Alpha"}),
			share("o3", {"validUntil": "2027-01-31T12:00:00.000Z", "message": "For Alpha"})], 3))
		const ctx = build()
		tryVerify(function() { return ctx.outgoing.model.length === 3 }, 3000)
		const rows = ctx.outgoing.model
		compare(rows[0].message, "For Alpha")
		compare(rows[0].state, "Active, until 31.01.2027", "The date is written as everywhere in the contracts")
		compare(rows[0].validUntilValue, "2027-01-31T12:00:00.000Z")
		compare(rows[1].validUntilValue, "")

		// Only the access changed: the shares with the same validity go together, each keeps its note
		let updates = ctx.page.termsUpdates(rows, "Edit", false, "", false, "")
		compare(updates.length, 2)
		compare(updates[0].shareIds, ["o1", "o3"])
		compare(updates[0].accessLevel, "Edit")
		compare(updates[0].validUntil, "2027-01-31T12:00:00.000Z")
		compare(updates[0].message, "For Alpha")
		compare(updates[1].shareIds, ["o2"])
		compare(updates[1].validUntil, "")

		// No level chosen for shares with different ones: each keeps its level, the new note goes to all
		updates = ctx.page.termsUpdates(rows, "", false, "", true, "New note")
		compare(updates.length, 2)
		compare(updates[0].accessLevel, "View")
		compare(updates[0].message, "New note")
		compare(updates[1].accessLevel, "Edit")
		compare(updates[1].message, "New note")

		// A validity chosen for all: one request
		updates = ctx.page.termsUpdates(rows, "View", true, "", false, "")
		compare(updates.length, 1)
		compare(updates[0].shareIds, ["o1", "o2", "o3"])
		compare(updates[0].message, "For Alpha")
	}

	// The dialog manager gives the terms after the dialog is made: the note of the shares is still shown in its field
	function test_theTermsDialogShowsTheNoteOfTheShares() {
		GqlTestTransport.queueResponse("GetOrganizationDocumentShares", answer([], 0))
		GqlTestTransport.queueResponse("GetOrganizationDocumentShares", answer([
			share("o1", {"accessLevel": "Edit", "message": "For review by Beta"})], 1))
		const ctx = build()
		tryVerify(function() { return ctx.outgoing.model.length === 1 }, 3000)

		testCase.useDialogs()
		ctx.page.openTermsDialog(["o1"])
		tryCompare(ModalDialogManager, "count", 1)
		const dialog = ModalDialogManager.topItem
		compare(dialog.accessLevel, "Edit")
		compare(dialog.message, "For review by Beta")
		let input = null
		tryVerify(function() { input = dialog.contentItem ? findItem(dialog.contentItem, "TermsMessageInput") : null; return input !== null }, 3000)
		compare(input.text, "For review by Beta")
		verify(!dialog.isMessageChanged)
	}

	// Some groups without a group is not saved: the dialog says to choose one
	function test_someGroupsNeedAGroup() {
		GqlTestTransport.queueResponse("GetOrganizationDocumentShares", answer([], 0))
		GqlTestTransport.queueResponse("GetOrganizationDocumentShares", answer([], 0))
		const ctx = build()

		testCase.useDialogs()
		ctx.page.openDistributionDialog(["in1"], "Groups", [])
		tryCompare(ModalDialogManager, "count", 1)
		const dialog = ModalDialogManager.topItem
		tryCompare(dialog, "mode", "Groups")
		verify(!dialog.isComplete)
		let note = null
		tryVerify(function() { note = dialog.contentItem ? findItem(dialog.contentItem, "DistributionGroupsMissing") : null; return note !== null }, 3000)
		verify(note.visible)

		dialog.selectedGroupIds = ["g1"]
		verify(dialog.isComplete)
		verify(!note.visible)
	}

	// The commands over the list take of the checked rows only those their state allows: an active share is not accepted again
	function test_theCommandsOfTheCheckedRowsFollowTheirStates() {
		GqlTestTransport.queueResponse("GetOrganizationDocumentShares", answer([
			share("in1", {"status": "Suspended", "isEffective": false}),
			share("in2", {"status": "Active"}),
			share("in3", {"status": "Declined", "isEffective": false})], 3))
		GqlTestTransport.queueResponse("GetOrganizationDocumentShares", answer([], 0))
		const ctx = build()
		tryVerify(function() { return ctx.incoming.model.length === 3 }, 3000)

		ctx.incoming.selectionManager.selectMultiple(["in2"])
		compare(ctx.page.distributableIncomingIds, ["in2"])
		compare(ctx.page.acceptableIncomingIds, [])
		compare(ctx.page.declinableIncomingIds, ["in2"])

		ctx.incoming.selectionManager.selectMultiple(["in1", "in2", "in3"])
		compare(ctx.page.distributableIncomingIds, ["in2"])
		compare(ctx.page.acceptableIncomingIds, ["in3"])
		compare(ctx.page.declinableIncomingIds, ["in1", "in2"])

		ctx.incoming.selectionManager.clear()
		compare(ctx.page.distributableIncomingIds, [])
		compare(ctx.page.acceptableIncomingIds, [])
		compare(ctx.page.declinableIncomingIds, [])
	}
}
