// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import QtTest 1.12
import imtcolgui 1.0
import imtauthgui 1.0

TestCase {
	id: testCase

	name: "TenantDirectorySearchPage"
	when: windowShown

	// Keeps every read of the address book to be answered later
	Component {
		id: tenantClientComp

		TenantManagementApiClient {
			property var reads: []

			signal subscriptionConnectionCodesChanged(var notification)

			function fetchAddressBookPage(tenantId, request, callback) {
				reads.push({tenant: tenantId, request: request, respond: callback})
			}
		}
	}

	// The directory: every search is answered later
	Component {
		id: directoryProviderComp

		FilterableSelectDataProvider {
			id: directoryProvider
			property var reads: []
			pageSize: 2

			function executeRequest(requestId, count, offset, filter) {
				reads.push({requestId: requestId, offset: offset, respond: function(rows) { directoryProvider.onRequestSuccess(requestId, rows) }})
			}

			function executeFetchByIds(requestId, ids) {
				directoryProvider.onFetchByIdsSuccess(requestId, [])
			}
		}
	}

	Component {
		id: contractsClientComp

		QtObject {
			property QtObject directoryDataProvider: null
			property var directoryProfile: null
			function fetchDirectoryProfile(tenantId) {}
		}
	}

	Component {
		id: stateComp

		QtObject {
			property bool canConnectOrganization: true
			function hasAnyPermission(ids) { return true }
			function hasPermission(id) { return true }
		}
	}

	Component {
		id: pageComp

		TenantDirectorySearchPage {
			width: 900
			height: 600
		}
	}

	function build() {
		const client = createTemporaryObject(tenantClientComp, testCase)
		const provider = createTemporaryObject(directoryProviderComp, testCase)
		const contracts = createTemporaryObject(contractsClientComp, testCase, {directoryDataProvider: provider})
		const state = createTemporaryObject(stateComp, testCase)
		const page = createTemporaryObject(pageComp, testCase.parent, {apiClient: client, contractsApiClient: contracts, stateManager: state, model: {m_id: "org"}})
		verify(page !== null)
		wait(0)
		return {client: client, provider: provider, page: page}
	}

	function organization(id) {
		return {id: id, title: "Organization " + id}
	}

	function lastRead(reads) {
		return reads[reads.length - 1]
	}

	// The address book is asked for the loaded organizations only, a new portion for its new ones
	function test_theRelationsOfTheLoadedOrganizations() {
		const ctx = build()
		const readsBefore = ctx.client.reads.length
		ctx.provider.fetch("org")
		lastRead(ctx.provider.reads).respond([organization("t1"), organization("t2")])
		tryVerify(function() { return ctx.client.reads.length > readsBefore }, 1000)

		const read = lastRead(ctx.client.reads)
		compare(read.tenant, "org")
		compare(read.request.text, "")
		compare(read.request.partnerIds, ["t1", "t2"])
		compare(read.request.offset, 0)
		compare(read.request.count, 6)
		read.respond({entries: [
			{kind: "IncomingRequest", partnerId: "t2"},
			{kind: "OutgoingRequest", partnerId: "t2"},
			{kind: "Partner", partnerId: "t1"}
		], totalCount: 3, incomingRequestCount: 4}, "")
		compare(ctx.page.relationOf("t1"), "partner")
		compare(ctx.page.relationOf("t2"), "sent")
		compare(ctx.page.relationText(ctx.page.relationOf("t1")), "In your address book")

		// The next portion asks for its organizations only
		ctx.provider.fetchMore()
		lastRead(ctx.provider.reads).respond([organization("t3")])
		tryVerify(function() { return lastRead(ctx.client.reads).request.partnerIds.indexOf("t3") >= 0 }, 1000)
		compare(lastRead(ctx.client.reads).request.partnerIds, ["t3"])
		lastRead(ctx.client.reads).respond({entries: [{kind: "IncomingRequest", partnerId: "t3"}], totalCount: 1, incomingRequestCount: 4}, "")
		compare(ctx.page.relationOf("t3"), "received")
		compare(ctx.page.relationOf("t1"), "partner")
	}

	// The address book changed: every loaded organization is asked again, the answers of the older reading are dropped
	function test_aChangeAsksAgain() {
		const ctx = build()
		ctx.provider.fetch("org")
		lastRead(ctx.provider.reads).respond([organization("t1"), organization("t2")])
		tryVerify(function() { return ctx.client.reads.length > 0 }, 1000)
		const older = lastRead(ctx.client.reads)

		ctx.client.connectionRequestApproved("c1")
		const newer = lastRead(ctx.client.reads)
		verify(newer !== older)
		compare(newer.request.partnerIds, ["t1", "t2"])

		newer.respond({entries: [{kind: "Partner", partnerId: "t2"}], totalCount: 1, incomingRequestCount: 0}, "")
		older.respond({entries: [{kind: "Partner", partnerId: "t1"}], totalCount: 1, incomingRequestCount: 0}, "")
		compare(ctx.page.relationOf("t1"), "")
		compare(ctx.page.relationOf("t2"), "partner")
	}

	// Many loaded organizations are asked a hundred at a time
	function test_manyOrganizationsAreAskedInParts() {
		const ctx = build()
		ctx.provider.pageSize = 250
		ctx.provider.fetch("org")
		const rows = []
		for (let i = 0; i < 250; i++)
			rows.push(organization("t" + i))
		lastRead(ctx.provider.reads).respond(rows)
		tryVerify(function() { return ctx.client.reads.length >= 3 }, 1000)
		wait(100)
		compare(ctx.client.reads.length, 3)
		compare(ctx.client.reads[0].request.partnerIds.length, 100)
		compare(ctx.client.reads[2].request.partnerIds.length, 50)
		compare(ctx.client.reads[2].request.count, 150)
	}
}
