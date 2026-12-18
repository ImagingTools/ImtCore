// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import QtTest 1.12
import imtauthgui 1.0

TestCase {
	id: testCase
	name: "TenantCounterpartiesPage"
	when: windowShown

	Component {
		id: clientComp
		ContractsApiClient {
			property var reads: []
			function fetchCounterpartyPage(tenantId, request, callback) {
				reads.push({tenant: tenantId, request: request, respond: callback})
			}
		}
	}

	Component {
		id: stateComp
		QtObject {
			property bool canView: true
			property bool canManageMembers: false
			function hasAnyPermission(ids) {
				return canView && ids.indexOf("/OrganizationManagement/Contracts/View") >= 0
			}
		}
	}

	Component {
		id: pageComp
		TenantCounterpartiesPage {
			width: 900
			height: 600
		}
	}

	function build() {
		const client = createTemporaryObject(clientComp, testCase)
		const state = createTemporaryObject(stateComp, testCase)
		const page = createTemporaryObject(pageComp, testCase.parent, {
			contractsApiClient: client, stateManager: state, model: {m_id: "org"}
		})
		verify(page !== null)
		// The page reads the list after its bindings settled
		wait(0)
		verify(client.reads.length > 0)
		return {client: client, page: page, state: state}
	}

	function lastRead(ctx) {
		return ctx.client.reads[ctx.client.reads.length - 1]
	}

	function counterparties(prefix, count) {
		const result = []
		for (let i = 0; i < count; i++)
			result.push({id: prefix + i, name: prefix + i, kind: "Organization", isActive: true, activeContractCount: 1})
		return result
	}

	// The editor asks the shown page to update right after it is made: the list is read once
	function test_creationReadsOnce() {
		const client = createTemporaryObject(clientComp, testCase)
		const state = createTemporaryObject(stateComp, testCase)
		const page = createTemporaryObject(pageComp, testCase.parent, {
			contractsApiClient: client, stateManager: state, model: {m_id: "org"}
		})
		verify(page !== null)
		page.updateGui()
		tryVerify(function() { return client.reads.length > 0 }, 1000)
		wait(200)
		compare(client.reads.length, 1)

		client.reads[0].respond({counterparties: counterparties("c", 2), totalCount: 2}, "")
		tryCompare(page.effectiveModel, "length", 2, 1000)
	}

	// A portion in the order of the server, with what binds each counterparty
	function test_rowsTellWhatBindsTheCounterparty() {
		const ctx = build()
		const read = lastRead(ctx)
		compare(read.tenant, "org")
		compare(read.request.activeOnly, false)
		compare(read.request.offset, 0)
		compare(read.request.count, 50)
		compare(read.request.text, "")
		read.respond({counterparties: [
			{id: "beta", name: "Beta", kind: "Organization", isActive: true, isInAddressBook: true, activeContractCount: 2,
				pendingContractCount: 1, endedContractCount: 0, since: "2026-01-01T12:00:00.000Z"},
			{id: "delta", name: "Delta", kind: "Organization", isActive: true, pendingContractCount: 1},
			{id: "golf", name: "Golf", kind: "Organization", isActive: false, endedContractCount: 3}
		], totalCount: 3}, "")

		const rows = ctx.page.effectiveModel
		compare(rows.length, 3)
		compare(rows[0].id, "beta")
		compare(rows[0].name, "Beta")
		compare(rows[0].kindText, "Organization")
		compare(rows[0].contractsText, "2 in force · 1 being agreed")
		compare(rows[0].statusText, "Partner")
		compare(rows[0].sinceText, ContractTexts.dateText("2026-01-01T12:00:00.000Z"))
		compare(rows[0].addressBookText, "Yes")
		compare(rows[1].contractsText, "1 being agreed")
		compare(rows[1].statusText, "Being agreed")
		compare(rows[1].sinceText, "")
		compare(rows[1].addressBookText, "")
		compare(rows[2].contractsText, "3 ended")
		compare(rows[2].statusText, "Former partner · organization inactive")
		compare(ctx.page.dataProvider.totalCount, 3)
		verify(!ctx.page.dataProvider.hasMore)
		verify(!ctx.page.showCreateButton)
	}

	function test_nextPortionStartsAfterTheLoadedRows() {
		const ctx = build()
		lastRead(ctx).respond({counterparties: counterparties("a", 50), totalCount: 70}, "")
		verify(ctx.page.dataProvider.hasMore)
		ctx.page.dataProvider.fetchMore()
		const next = lastRead(ctx)
		compare(next.request.offset, 50)
		compare(next.request.count, 50)
		next.respond({counterparties: counterparties("b", 20), totalCount: 70}, "")
		compare(ctx.page.effectiveModel.length, 70)
		verify(!ctx.page.dataProvider.hasMore)
	}

	// The filters are the server's: the search and "in force only" start the list again
	function test_theFiltersAreAskedFromTheServer() {
		const ctx = build()
		lastRead(ctx).respond({counterparties: counterparties("a", 3), totalCount: 3}, "")
		const readsBefore = ctx.client.reads.length
		ctx.page.activeOnly = true
		wait(0)
		verify(ctx.client.reads.length > readsBefore)
		const read = lastRead(ctx)
		verify(read.request.activeOnly)
		compare(read.request.offset, 0)
		read.respond({counterparties: counterparties("c", 1), totalCount: 1}, "")
		compare(ctx.page.effectiveModel.length, 1)

		ctx.page.dataProvider.fetch("bet")
		compare(lastRead(ctx).request.text, "bet")
		verify(lastRead(ctx).request.activeOnly)
	}

	// A row opens the contracts with the counterparty
	function test_aRowOpensItsContracts() {
		const ctx = build()
		lastRead(ctx).respond({counterparties: [{id: "beta", name: "Beta", activeContractCount: 1}], totalCount: 1}, "")
		const spy = createTemporaryQmlObject('import QtTest 1.12; SignalSpy { signalName: "contractsRequested" }', testCase)
		spy.target = ctx.page
		ctx.page.openItem("beta")
		compare(spy.count, 1)
		compare(spy.signalArguments[0][0], "beta")
		compare(spy.signalArguments[0][1], "Beta")
		ctx.page.openItem("unknown")
		compare(spy.count, 1)
	}

	// Another organization starts again and drops the answer for the old one
	function test_anotherOrganizationIgnoresTheOldAnswer() {
		const ctx = build()
		const old = lastRead(ctx)
		ctx.page.model = {m_id: "different"}
		wait(0)
		const now = lastRead(ctx)
		verify(now !== old)
		compare(now.tenant, "different")
		old.respond({counterparties: counterparties("old", 2), totalCount: 2}, "")
		compare(ctx.page.effectiveModel.length, 0)
		now.respond({counterparties: counterparties("new", 1), totalCount: 1}, "")
		compare(ctx.page.effectiveModel.length, 1)
		compare(ctx.page.effectiveModel[0].id, "new0")
	}

	function test_aChangedContractReadsTheLoadedRowsAgain() {
		const ctx = build()
		lastRead(ctx).respond({counterparties: counterparties("a", 50), totalCount: 120}, "")
		ctx.page.dataProvider.fetchMore()
		lastRead(ctx).respond({counterparties: counterparties("b", 50), totalCount: 120}, "")
		const readsBefore = ctx.client.reads.length
		ctx.client.contractNotified("k1", "org", "", "")
		compare(ctx.client.reads.length, readsBefore + 1)
		compare(lastRead(ctx).request.offset, 0)
		compare(lastRead(ctx).request.count, 100)
		ctx.client.contractNotified("k2", "another", "", "")
		compare(ctx.client.reads.length, readsBefore + 1)
	}

	function test_failedReadShowsTheError() {
		const ctx = build()
		lastRead(ctx).respond(null, "Server is not reachable")
		compare(ctx.page.listError, "Server is not reachable")
	}
}
