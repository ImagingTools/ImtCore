// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import QtTest 1.12
import Acf 1.0
import imtcontrols 1.0
import imtauthgui 1.0

TestCase {
	id: testCase
	name: "TenantContractsPage"
	when: windowShown

	// The buttons get their size from the decorator, which the test application has no style for
	Component {
		id: buttonDecoratorComp
		ButtonDecorator {}
	}

	property var previousButtonDecorator: null

	function initTestCase(){
		previousButtonDecorator = Style.buttonDecorator
		Style.buttonDecorator = buttonDecoratorComp
	}

	function cleanupTestCase(){
		Style.buttonDecorator = previousButtonDecorator
	}

	Component {
		id: clientComp
		ContractsApiClient {
			property var reads: []
			property var contractReads: []
			property var myReads: []
			function fetchContractPage(tenantId, request, callback) {
				reads.push({tenant: tenantId, request: request, respond: callback})
			}
			function fetchMyContracts(request, callback) {
				myReads.push({request: request, respond: callback})
			}
			function fetchContract(tenantId, contractId, callback) {
				contractReads.push({tenant: tenantId, id: contractId, respond: callback})
			}
		}
	}

	Component {
		id: stateComp
		QtObject {
			property bool canView: true
			property bool canManageMembers: false
			property bool canSignContracts: true
			function hasAnyPermission(ids) {
				return canView && ids.indexOf("/OrganizationManagement/Contracts/View") >= 0
			}
		}
	}

	Component {
		id: pageComp
		TenantContractsPage {
			width: 900
			height: 600
			property string lastOpened: ""
			function openEdit(itemId, itemName, itemDescription) {
				lastOpened = itemId
			}
		}
	}

	function build(canView) {
		const client = createTemporaryObject(clientComp, testCase)
		const state = createTemporaryObject(stateComp, testCase, {canView: canView})
		const page = createTemporaryObject(pageComp, testCase.parent, {
			contractsApiClient: client, stateManager: state, model: {m_id: "org"}
		})
		verify(page !== null)
		// The page reads the list after its bindings settled
		wait(0)
		verify(client.reads.length > 0)
		return {client: client, page: page, state: state}
	}

	// The table of the list, found by its columns
	function tableOf(item) {
		if (item.columnIds !== undefined && item.table !== undefined && item.filterText !== undefined)
			return item
		for (let i = 0; i < item.children.length; i++) {
			const found = testCase.tableOf(item.children[i])
			if (found)
				return found
		}
		return null
	}

	function lastRead(ctx) {
		return ctx.client.reads[ctx.client.reads.length - 1]
	}

	function contracts(prefix, count) {
		const result = []
		for (let i = 0; i < count; i++)
			result.push({id: prefix + i, name: prefix + i, state: "Active"})
		return result
	}

	function test_rowsKeepTheServerOrderAndThePersonalResponse() {
		const ctx = build(true)
		const read = lastRead(ctx)
		compare(read.tenant, "org")
		compare(read.request.myGroupsOnly, false)
		compare(read.request.offset, 0)
		compare(read.request.count, 50)
		compare(read.request.text, "")
		read.respond({contracts: [
			{id: "group", name: "Group", state: "Active", isMember: true, memberState: "Pending"},
			{id: "partner", name: "Partner", state: "Active", isMyTurnToSign: true},
			{id: "auto", name: "Automatic", state: "Active", isMember: true},
			{id: "otherProduct", name: "Other", state: "Draft", isReadOnly: true}
		], totalCount: 4}, "")
		const rows = ctx.page.effectiveModel
		compare(rows.length, 4)
		compare(rows[0].id, "group")
		compare(rows[0].isReadOnly, false)
		verify(rows[0].isMyGroup)
		compare(rows[0].stateText, ContractTexts.contractStateText("Active"))
		compare(rows[0].answerText, "Reply needed")
		compare(rows[1].id, "partner")
		compare(rows[1].answerText, "")
		verify(rows[1].stateText.indexOf("your signature is awaited") > 0)
		ctx.state.canSignContracts = false
		compare(ctx.page.rowOf({id: "partner", name: "Partner", state: "Active", isMyTurnToSign: true}).stateText,
				ContractTexts.contractStateText("Active"), "Who may not sign is not asked to")
		compare(rows[2].answerText, "Not required")
		verify(rows[3].isReadOnly)
		verify(rows[3].isOfOtherProduct)
		verify(ctx.page.hasOtherProducts)
		// The table shows the column of the product that came with the rows
		const table = testCase.tableOf(ctx.page)
		verify(table !== null)
		tryCompare(table.table.headers, "count", ctx.page.columnIds.length)
		verify(table.table.getHeaderIndex("productId") >= 0)
		// The shares of the widths follow the columns they were given for
		const widths = table.table.widthDecorator
		compare(widths.getData("WidthPercent", table.table.getHeaderIndex("productId")), 8)
		compare(widths.getData("WidthPercent", table.table.getHeaderIndex("period")), 18)
		compare(ctx.page.dataProvider.totalCount, 4)
		verify(!ctx.page.dataProvider.hasMore)
	}

	// The editor of an organization makes the page and shows it in one step: the list is read once
	function test_pageMadeAndShownInOneStepReadsOnce() {
		const client = createTemporaryObject(clientComp, testCase)
		const state = createTemporaryObject(stateComp, testCase, {canView: true})
		const page = createTemporaryObject(pageComp, testCase.parent, {
			visible: false, contractsApiClient: client, stateManager: state, model: {m_id: "org"}
		})
		verify(page !== null)
		page.visible = true
		wait(0)
		compare(client.reads.length, 1)
	}

	function test_nextPortionStartsAfterTheLoadedRows() {
		const ctx = build(true)
		lastRead(ctx).respond({contracts: contracts("a", 50), totalCount: 120}, "")
		compare(ctx.page.effectiveModel.length, 50)
		verify(ctx.page.dataProvider.hasMore)
		ctx.page.dataProvider.fetchMore()
		const next = lastRead(ctx)
		compare(next.request.offset, 50)
		compare(next.request.count, 50)
		next.respond({contracts: contracts("b", 20), totalCount: 120}, "")
		compare(ctx.page.effectiveModel.length, 70)
		compare(ctx.page.effectiveModel[50].id, "b0")
		verify(!ctx.page.dataProvider.hasMore)
		compare(ctx.page.dataProvider.totalCount, 120)
	}

	function test_myGroupsFilterIsAskedFromTheServer() {
		const ctx = build(true)
		lastRead(ctx).respond({contracts: contracts("a", 3), totalCount: 3}, "")
		const readsBefore = ctx.client.reads.length
		ctx.page.myGroupsOnly = true
		wait(0)
		verify(ctx.client.reads.length > readsBefore)
		const read = lastRead(ctx)
		verify(read.request.myGroupsOnly)
		compare(read.request.offset, 0)
		read.respond({contracts: [{id: "mine", state: "Active", isMember: true, memberState: "Accepted"}], totalCount: 1}, "")
		compare(ctx.page.effectiveModel.length, 1)
		compare(ctx.page.effectiveModel[0].id, "mine")
	}

	// The page of the counterparties opens the contracts with one of them; "Show all" asks for all again
	function test_theContractsWithACounterparty() {
		const ctx = build(true)
		lastRead(ctx).respond({contracts: contracts("a", 3), totalCount: 3}, "")
		compare(lastRead(ctx).request.counterpartyId, "")

		const readsBefore = ctx.client.reads.length
		ctx.page.counterpartyName = "Beta"
		ctx.page.counterpartyId = "beta-id"
		wait(0)
		verify(ctx.client.reads.length > readsBefore)
		const read = lastRead(ctx)
		compare(read.request.counterpartyId, "beta-id")
		compare(read.request.offset, 0)
		read.respond({contracts: contracts("b", 1), totalCount: 1}, "")
		compare(ctx.page.effectiveModel.length, 1)

		const label = findChild(ctx.page, "ContractsCounterpartyFilter")
		verify(label && label.visible, "The filter is shown")
		verify(label.text.indexOf("Beta") >= 0, label.text)
		const spy = createTemporaryQmlObject('import QtTest 1.12; SignalSpy { signalName: "counterpartyFilterCleared" }', testCase)
		spy.target = ctx.page
		const clear = findChild(ctx.page, "ContractsCounterpartyFilterClear")
		// The row of the options places the link, just shown, when it is polished (Qt 6.11)
		waitForRendering(clear)
		mouseClick(clear)
		compare(spy.count, 1)

		ctx.page.counterpartyId = ""
		wait(0)
		compare(lastRead(ctx).request.counterpartyId, "")
		verify(!findChild(ctx.page, "ContractsCounterpartyFilter").visible)
	}

	// A member without the view of the contracts of the organization gets the filter too, without "My groups"
	function test_theCounterpartyFilterForAMember() {
		const ctx = build(false)
		ctx.page.counterpartyId = "beta-id"
		wait(0)
		verify(findChild(ctx.page, "ContractsCounterpartyFilter").visible)
		verify(!findChild(ctx.page, "ContractsMyGroupsFilter").visible)
	}

	function test_memberOnlyAndIgnoresOldOrganizationResponse() {
		const ctx = build(true)
		const old = lastRead(ctx)
		ctx.state.canView = false
		ctx.page.model = {m_id: "different"}
		wait(0)
		const now = lastRead(ctx)
		verify(now !== old)
		compare(now.tenant, "different")
		verify(now.request.myGroupsOnly)
		old.respond({contracts: [{id: "otherOrgDraft", state: "Draft"}], totalCount: 1}, "")
		compare(ctx.page.effectiveModel.length, 0)
		compare(ctx.page.dataProvider.totalCount, 0)
		now.respond({contracts: [{id: "mine", state: "Active", isMember: true, memberState: "Accepted", isReadOnly: true}], totalCount: 1}, "")
		compare(ctx.page.effectiveModel.length, 1)
		compare(ctx.page.effectiveModel[0].id, "mine")
		verify(ctx.page.effectiveModel[0].isReadOnly)
		// Read only for a member is not a contract of another product
		verify(!ctx.page.hasOtherProducts)
		verify(!ctx.page.showCreateButton)
	}

	function test_failedReadShowsTheError() {
		const ctx = build(true)
		lastRead(ctx).respond(null, "Server is not reachable")
		compare(ctx.page.listError, "Server is not reachable")
		compare(ctx.page.effectiveModel.length, 0)
	}

	function test_notificationOpensTheContractByIdOutsideTheList() {
		const ctx = build(true)
		lastRead(ctx).respond({contracts: [], totalCount: 0}, "")
		ctx.page.contractToOpenId = "partner"
		compare(ctx.client.contractReads.length, 1)
		compare(ctx.client.contractReads[0].tenant, "org")
		compare(ctx.client.contractReads[0].id, "partner")
		ctx.client.contractReads[0].respond({contract: {id: "partner", number: "C-1", name: "Partner"}}, "")
		compare(ctx.page.lastOpened, "partner")
	}

	function test_notifiedChangeReadsTheLoadedRowsAgain() {
		const ctx = build(true)
		lastRead(ctx).respond({contracts: contracts("a", 50), totalCount: 120}, "")
		ctx.page.dataProvider.fetchMore()
		lastRead(ctx).respond({contracts: contracts("b", 50), totalCount: 120}, "")
		const readsBefore = ctx.client.reads.length
		ctx.client.contractNotified("a3", "org", "", "")
		compare(ctx.client.reads.length, readsBefore + 1)
		const read = lastRead(ctx)
		compare(read.request.offset, 0)
		compare(read.request.count, 100)
		// The rows stay until the answer
		compare(ctx.page.effectiveModel.length, 100)
		ctx.client.contractNotified("x", "another", "", "")
		compare(ctx.client.reads.length, readsBefore + 1)
	}

	// A user with no contract yet is put into one: the open list of the user reads its contracts again
	function test_theUserWithNoContractSeesTheNotifiedOne() {
		const client = createTemporaryObject(clientComp, testCase)
		const page = createTemporaryObject(pageComp, testCase.parent, {side: "User", contractsApiClient: client})
		verify(page !== null)
		wait(0)
		compare(client.myReads.length, 1)
		client.myReads[0].respond({contracts: [], totalCount: 0, unansweredCount: 0}, "")
		compare(page.effectiveModel.length, 0)

		client.contractNotified("c1", "org", "", "")
		wait(0)
		compare(client.myReads.length, 2)
		verify(client.myReads[1].request.count > 0)
		client.myReads[1].respond({contracts: [{id: "c1", number: "C-1", name: "Data", state: "Active"}], totalCount: 1, unansweredCount: 1}, "")
		compare(page.effectiveModel.length, 1)
		compare(page.unansweredCount, 1)
	}
}
