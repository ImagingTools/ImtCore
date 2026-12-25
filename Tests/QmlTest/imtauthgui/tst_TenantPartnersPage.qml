// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import QtTest 1.12
import Acf 1.0
import imtcontrols 1.0
import imtauthgui 1.0

TestCase {
	id: testCase

	name: "TenantPartnersPage"
	when: windowShown

	// Opened dialogs get their items: the tests read and answer them
	Component {
		id: testDialogViewComp

		DialogTestView {
		}
	}

	// Keeps every read of the address book to be answered later, and every command
	Component {
		id: clientComp

		TenantManagementApiClient {
			property var reads: []
			property var commands: []

			signal subscriptionConnectionCodesChanged(var notification)
			signal subscriptionsResumed()

			function fetchAddressBookPage(tenantId, request, callback) {
				reads.push({tenant: tenantId, request: request, respond: callback})
			}
			function approveConnectionRequest(requestId, tenantId) { commands.push("approve " + requestId + " " + tenantId) }
			function rejectConnectionRequest(requestId, tenantId) { commands.push("reject " + requestId + " " + tenantId) }
			function cancelConnectionRequest(requestId, tenantId) { commands.push("cancel " + requestId + " " + tenantId) }
			function removeConnection(connectionId, tenantId) { commands.push("remove " + connectionId + " " + tenantId) }
			function createConnectionRequest(sourceTenantId, connectionCode, message, targetTenantId) {
				commands.push("request " + sourceTenantId + " " + connectionCode + " " + targetTenantId + " " + message)
			}
		}
	}

	Component {
		id: stateComp

		QtObject {
			property bool canConnectOrganization: true
			property bool canManageOrganizationConnections: true
			property bool canViewContracts: false
			function hasAnyPermission(ids) { return true }
			function hasPermission(id) { return true }
		}
	}

	Component {
		id: connectionsClientComp

		UserConnectionsApiClient {
			property var invitations: []

			function inviteUserConnection(tenantId, identifier, message, callback) {
				invitations.push({tenant: tenantId, identifier: identifier, message: message, respond: callback})
			}
		}
	}

	// Keeps the reads of the contracts
	QtObject {
		id: directoryProvider
	}

	Component {
		id: contractsClientComp

		ContractsApiClient {
			property var reads: []

			function fetchContractPage(tenantId, request, callback) {
				reads.push({tenant: tenantId, request: request})
			}
		}
	}

	Component {
		id: pageComp

		TenantPartnersPage {
			width: 900
			height: 600
		}
	}

	function build() {
		const client = createTemporaryObject(clientComp, testCase)
		const state = createTemporaryObject(stateComp, testCase)
		const page = createTemporaryObject(pageComp, testCase.parent, {apiClient: client, stateManager: state, model: {m_id: "org"}})
		verify(page !== null)
		verify(page.visible, "The page is shown")
		// The page reads the list after its bindings settled
		tryVerify(function() { return client.reads.length > 0 }, 1000)
		// The reads of the creation are done; the last one is answered
		wait(50)
		return {client: client, page: page}
	}

	// A page made and shown in one step reads its list once: its own reload goes with the one of the new provider
	function test_pageMadeAndShownInOneStepReadsOnce() {
		const client = createTemporaryObject(clientComp, testCase)
		const state = createTemporaryObject(stateComp, testCase)
		const page = createTemporaryObject(pageComp, testCase.parent, {visible: false, apiClient: client, stateManager: state, model: {m_id: "org"}})
		verify(page !== null)
		page.visible = true
		wait(0)
		compare(client.reads.length, 1)
		wait(50)
		compare(client.reads.length, 1)
	}

	function cleanup() {
		while (ModalDialogManager.count > 0)
			ModalDialogManager.closeDialog()
		AuthorizationController.currentTenantId = ""
		AuthorizationController.userTokenProvider.permissions = []
		AuthorizationController.connectionCodesEnabled = true
	}

	function lastRead(ctx) {
		return ctx.client.reads[ctx.client.reads.length - 1]
	}

	function partners(prefix, count) {
		const result = []
		for (let i = 0; i < count; i++)
			result.push({id: "connection:" + prefix + i, kind: "Partner", connectionId: prefix + i, partnerId: "p" + prefix + i, partnerName: prefix + i})
		return result
	}

	function answerFirstRead(ctx) {
		lastRead(ctx).respond({entries: [
			{id: "request:in", kind: "IncomingRequest", requestId: "in", partnerId: "x", partnerName: "X", message: "Let us work together",
				since: "2026-01-02T12:00:00.000Z"},
			{id: "request:out", kind: "OutgoingRequest", requestId: "out", partnerId: "y", partnerName: "Y"},
			{id: "connection:c1", kind: "Partner", connectionId: "c1", partnerId: "p1", partnerName: ""}
		], totalCount: 3, incomingRequestCount: 1}, "")
	}

	// A portion in the order of the server: the answers wanted from this organization first, then the requests sent, then the partners
	function test_rowsInTheOrderOfTheServer() {
		const ctx = build()
		const read = lastRead(ctx)
		compare(read.tenant, "org")
		compare(read.request.text, "")
		compare(read.request.offset, 0)
		compare(read.request.count, 50)
		compare(read.request.partnerIds.length, 0)
		answerFirstRead(ctx)

		const rows = ctx.page.effectiveModel
		compare(rows.length, 3)
		compare(rows[0].id, "request:in")
		compare(rows[0].kind, "incomingRequest")
		compare(rows[0].requestId, "in")
		compare(rows[0].partner, "X")
		compare(rows[0].message, "Let us work together")
		compare(rows[0].state, "Waiting for your answer")
		compare(rows[0].sinceText, ContractTexts.dateText("2026-01-02T12:00:00.000Z"))
		compare(rows[1].kind, "outgoingRequest")
		compare(rows[1].state, "Waiting for the partner")
		compare(rows[1].sinceText, "")
		compare(rows[2].kind, "partner")
		compare(rows[2].connectionId, "c1")
		compare(rows[2].partnerId, "p1")
		compare(rows[2].partner, "Unknown organization")
		compare(rows[2].state, "In the address book")
		compare(ctx.page.dataProvider.totalCount, 3)
		compare(ctx.page.dataProvider.incomingRequestCount, 1)
		verify(!ctx.page.dataProvider.hasMore)
	}

	function test_nextPortionStartsAfterTheLoadedRows() {
		const ctx = build()
		lastRead(ctx).respond({entries: partners("a", 50), totalCount: 70, incomingRequestCount: 0}, "")
		verify(ctx.page.dataProvider.hasMore)
		ctx.page.dataProvider.fetchMore()
		const next = lastRead(ctx)
		compare(next.request.offset, 50)
		compare(next.request.count, 50)
		next.respond({entries: partners("b", 20), totalCount: 70, incomingRequestCount: 0}, "")
		compare(ctx.page.effectiveModel.length, 70)
		verify(!ctx.page.dataProvider.hasMore)
	}

	// The search is the server's and starts the list again
	function test_theSearchIsAskedFromTheServer() {
		const ctx = build()
		answerFirstRead(ctx)
		ctx.page.dataProvider.fetch("bet")
		const read = lastRead(ctx)
		compare(read.request.text, "bet")
		compare(read.request.offset, 0)
		read.respond({entries: partners("bet", 1), totalCount: 1, incomingRequestCount: 1}, "")
		compare(ctx.page.effectiveModel.length, 1)
		compare(ctx.page.dataProvider.incomingRequestCount, 1)
	}

	// A command takes the IDs of its row; a row answers only the commands of its kind, one at a time
	function test_theCommandsTakeTheIdsOfTheRow() {
		const ctx = build()
		answerFirstRead(ctx)

		ctx.page.answer("request:in", true)
		compare(ctx.page.busyRowId, "request:in")
		ctx.page.busyRowId = ""
		ctx.page.answer("request:in", false)
		ctx.page.busyRowId = ""
		ctx.page.withdraw("request:out")
		ctx.page.busyRowId = ""
		ctx.page.answer("request:out", true)
		ctx.page.withdraw("connection:c1")
		ctx.page.answer("connection:c1", false)
		ctx.page.answer("unknown", true)
		compare(ctx.client.commands, ["approve in org", "reject in org", "cancel out org"])

		ctx.client.connectionRequestApproved("new")
		compare(ctx.page.busyRowId, "")
	}

	function findButtons(item, text, result) {
		// The decorators that give the buttons their size are not loaded here: shown is enough
		if (item.text === text && item.visible && item.clicked !== undefined)
			result.push(item)
		for (let i = 0; i < item.children.length; ++i)
			findButtons(item.children[i], text, result)
		return result
	}

	// The answer to a request and the withdrawal of an own one are buttons on their rows
	function test_theRowsShowTheirButtons() {
		const ctx = build()
		answerFirstRead(ctx)
		tryVerify(function() { return findButtons(ctx.page, "Accept", []).length === 1 }, 2000, "Accept on the incoming request")
		compare(findButtons(ctx.page, "Decline", []).length, 1)
		compare(findButtons(ctx.page, "Withdraw", []).length, 1)
	}

	function test_thePermissionsOfAPartnerAreChangedByTheOrganizationThatSetItUp_data() {
		return [
			{tag: "allowed", tenantId: "org", permissions: ["/OrganizationManagement/Add"], count: 1},
			{tag: "without the permission", tenantId: "org", permissions: ["/OrganizationManagement/View"], count: 0},
			{tag: "from another organization", tenantId: "other", permissions: ["/OrganizationManagement/Add"], count: 0},
			{tag: "in the personal space", tenantId: "", permissions: ["/OrganizationManagement/Add"], count: 0}
		]
	}

	// Only a partner the organization set up has the button, in the session of this organization
	function test_thePermissionsOfAPartnerAreChangedByTheOrganizationThatSetItUp(data) {
		AuthorizationController.currentTenantId = data.tenantId
		AuthorizationController.userTokenProvider.permissions = data.permissions
		const ctx = build()
		lastRead(ctx).respond({entries: [
			{id: "connection:c1", kind: "Partner", connectionId: "c1", partnerId: "p1", partnerName: "Beta", isSetUpByOrganization: true},
			{id: "connection:c2", kind: "Partner", connectionId: "c2", partnerId: "p2", partnerName: "Gamma", isSetUpByOrganization: false}
		], totalCount: 2, incomingRequestCount: 0}, "")
		tryVerify(function() { return findButtons(ctx.page, "Remove", []).length === 2 }, 2000, "Both partners are shown")
		compare(findButtons(ctx.page, "Permissions", []).length, data.count)
	}

	// Notifications of the partner, e.g. an incoming request, show without a reload; a burst reads the loaded rows once
	function test_aBurstOfNotificationsReadsOnce() {
		const ctx = build()
		lastRead(ctx).respond({entries: partners("a", 50), totalCount: 60, incomingRequestCount: 0}, "")
		ctx.page.dataProvider.fetchMore()
		lastRead(ctx).respond({entries: partners("b", 10), totalCount: 60, incomingRequestCount: 0}, "")
		compare(ctx.page.effectiveModel.length, 60)
		const readsBefore = ctx.client.reads.length

		ctx.client.subscriptionConnectionCodesChanged({"notificationType": "ConnectionRequestReceived"})
		ctx.client.subscriptionConnectionCodesChanged({"notificationType": "ConnectionRequestReceived"})
		ctx.client.subscriptionsResumed()

		tryCompare(ctx.client.reads, "length", readsBefore + 1, 3000)
		wait(300)
		compare(ctx.client.reads.length, readsBefore + 1)
		// The loaded rows are read again, so the list keeps its place
		compare(lastRead(ctx).request.offset, 0)
		compare(lastRead(ctx).request.count, 60)
	}

	// An own command and the notification it causes read once
	function test_anOwnCommandAndItsNotificationReadOnce() {
		const ctx = build()
		answerFirstRead(ctx)
		const readsBefore = ctx.client.reads.length

		ctx.client.connectionRemoved("c1")
		ctx.client.subscriptionConnectionCodesChanged({"notificationType": "ConnectionRemoved"})

		tryCompare(ctx.client.reads, "length", readsBefore + 1, 3000)
		wait(300)
		compare(ctx.client.reads.length, readsBefore + 1)
	}

	// A hidden page reads when it is shown, once for every notification it missed
	function test_aHiddenPageReadsWhenShown() {
		const ctx = build()
		answerFirstRead(ctx)
		const readsBefore = ctx.client.reads.length

		ctx.page.visible = false
		ctx.client.subscriptionConnectionCodesChanged({"notificationType": "ConnectionRequestApproved"})
		ctx.client.subscriptionConnectionCodesChanged({"notificationType": "ConnectionRemoved"})
		wait(300)
		compare(ctx.client.reads.length, readsBefore)

		ctx.page.visible = true
		tryVerify(function() { return ctx.client.reads.length > readsBefore }, 3000)
		wait(300)
		compare(ctx.client.reads.length, readsBefore + 1)
	}

	// A row opens the card of the partner in place of the list; the card says how the organization is connected with it
	function test_aRowOpensTheCardOfThePartner() {
		createTemporaryObject(testDialogViewComp, testCase.parent)
		const ctx = build()
		answerFirstRead(ctx)
		ctx.page.openItem("connection:c1")
		verify(ctx.page.editorOpen, "The card is shown in place of the list")
		compare(ctx.page.openRow.partnerId, "p1")
		compare(ctx.page.editorTitle, "Unknown organization")

		let card = null
		tryVerify(function() {
			card = findChild(ctx.page, "PartnerCardPages")
			return card !== null
		}, 2000)
		let state = null
		tryVerify(function() {
			state = findChild(card, "PartnerStateText")
			return state !== null
		}, 2000)
		compare(state.text, "In the address book")
		compare(card.getIndexById("Contracts"), -1, "No transport of the contracts, no tab Contracts")

		// Removing asks first, with the consequence, and the card closes once the partner is gone
		const remove = findChild(card, "PartnerRemoveButton")
		verify(remove.visible)
		remove.clicked()
		tryCompare(ModalDialogManager, "count", 1)
		tryVerify(function(){ return ModalDialogManager.topItem !== null })
		ModalDialogManager.topItem.finished(Enums.yes)
		ModalDialogManager.closeDialog()
		compare(ctx.client.commands[ctx.client.commands.length - 1], "remove c1 org")
		ctx.client.connectionRemoved("c1")
		verify(!ctx.page.editorOpen, "The card of the removed partner is closed")
	}

	// A request has no partner to remove yet: its card offers no removal
	function test_theCardOfARequestOffersNoRemoval() {
		const ctx = build()
		answerFirstRead(ctx)
		ctx.page.openItem("request:in")
		let card = null
		tryVerify(function() {
			card = findChild(ctx.page, "PartnerCardPages")
			return card !== null && findChild(card, "PartnerMessageText") !== null
		}, 2000)
		compare(findChild(card, "PartnerMessageText").text, "Let us work together")
		verify(!findChild(card, "PartnerRemoveButton").visible)
	}

	// Who sees the contracts finds those with the partner in its card, and only those
	function test_theCardListsTheContractsWithThePartner() {
		const ctx = build()
		const contracts = createTemporaryObject(contractsClientComp, testCase)
		ctx.page.stateManager.canViewContracts = true
		ctx.page.contractsApiClient = contracts
		answerFirstRead(ctx)
		ctx.page.openItem("connection:c1")
		let card = null
		tryVerify(function() {
			card = findChild(ctx.page, "PartnerCardPages")
			return card !== null && card.getIndexById("Contracts") >= 0
		}, 2000)
		card.activatePage(card.getIndexById("Contracts"))
		const contractsPage = card.getPageById("Contracts")
		verify(contractsPage !== null)
		compare(contractsPage.counterpartyId, "p1")
		verify(contractsPage.counterpartyFixed, "The card keeps its partner")
		tryVerify(function() { return contracts.reads.length > 0 }, 2000)
		compare(contracts.reads[contracts.reads.length - 1].request.counterpartyId, "p1")
	}

	// Without connection codes Add partner stays for the directory and the users; with none of them it is hidden
	function test_withoutConnectionCodesAddPartnerNeedsAnotherWay() {
		AuthorizationController.connectionCodesEnabled = false
		const ctx = build()
		answerFirstRead(ctx)
		verify(!ctx.page.__canAddPartner, "Only the code was a way")

		ctx.page.canFindInDirectory = true
		ctx.page.contractsApiClient = createTemporaryObject(contractsClientComp, testCase)
		verify(!ctx.page.__canAddPartner, "The directory needs its search")
		ctx.page.contractsApiClient.directoryDataProvider = directoryProvider
		verify(ctx.page.__canAddPartner, "The directory is a way")
		ctx.page.invitePartner()
		compare(ModalDialogManager.count, 1)
	}

	// The answer of the dialog Add partner goes by its way: the code, the organization of the directory or the user
	function test_anAdditionGoesByItsWay() {
		const ctx = build()
		answerFirstRead(ctx)
		ctx.page.sendAddition("Code", "abc", "", "", "Hello")
		compare(ctx.client.commands[ctx.client.commands.length - 1], "request org abc  Hello")
		ctx.page.busyRowId = ""
		ctx.page.sendAddition("Directory", "", "t9", "", "")
		compare(ctx.client.commands[ctx.client.commands.length - 1], "request org  t9 ")
		ctx.page.busyRowId = ""

		const invitations = []
		ctx.page.connectionsApiClient = createTemporaryObject(connectionsClientComp, testCase, {"invitations": invitations})
		ctx.page.sendAddition("User", "", "", "anna@example.com", "Hi")
		compare(ctx.page.connectionsApiClient.invitations.length, 1)
		compare(ctx.page.connectionsApiClient.invitations[0].identifier, "anna@example.com")
		ctx.page.connectionsApiClient.invitations[0].respond({"requestId": "r1"}, "")
		compare(ctx.page.busyRowId, "")
	}
}
