// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import QtTest 1.12
import imtauthgui 1.0

TestCase {
	id: testCase
	name: "TenantReceivedPermissionsPage"
	when: windowShown

	Component {
		id: clientComp
		ContractsApiClient {
			property var reads: []
			property int pageReads: 0
			function fetchReceivedGroups(tenantId, callback) {
				reads.push({tenant: tenantId, respond: callback})
			}
			function fetchContractPage(tenantId, request, callback) {
				pageReads++
			}
		}
	}

	Component {
		id: pageComp
		TenantReceivedPermissionsPage {
		}
	}

	function build() {
		const client = createTemporaryObject(clientComp, testCase)
		const page = createTemporaryObject(pageComp, testCase.parent, {contractsApiClient: client, model: {m_id: "org"}})
		verify(page !== null)
		tryVerify(function() { return client.reads.length > 0 })
		return {client: client, page: page}
	}

	function test_readsTheGroupsWithoutTheContracts() {
		const ctx = build()
		const read = ctx.client.reads[ctx.client.reads.length - 1]
		compare(read.tenant, "org")
		compare(ctx.client.pageReads, 0)
		verify(!ctx.page.__loaded)
		read.respond(["g1", "g2"], "")
		verify(ctx.page.__loaded)
		compare(ctx.page.receivedGroupIds, ["g1", "g2"])
	}

	function test_answerForAnotherOrganizationIsDropped() {
		const ctx = build()
		const old = ctx.client.reads[ctx.client.reads.length - 1]
		ctx.page.model = {m_id: "different"}
		old.respond(["foreign"], "")
		verify(!ctx.page.__loaded)
		compare(ctx.page.receivedGroupIds, [])
	}

	function test_pageMadeHiddenReadsOnceWhenShown() {
		const client = createTemporaryObject(clientComp, testCase)
		const page = createTemporaryObject(pageComp, testCase.parent, {contractsApiClient: client, model: {m_id: "org"}, visible: false})
		wait(50)
		compare(client.reads.length, 0)
		page.visible = true
		wait(50)
		compare(client.reads.length, 1)
	}

	function test_pageMadeShownReadsOnce() {
		const client = createTemporaryObject(clientComp, testCase)
		createTemporaryObject(pageComp, testCase.parent, {contractsApiClient: client, model: {m_id: "org"}})
		wait(50)
		compare(client.reads.length, 1)
	}

	function test_failedReadKeepsTheGroupsUnloaded() {
		const ctx = build()
		ctx.client.reads[ctx.client.reads.length - 1].respond(null, "Server is not reachable")
		verify(!ctx.page.__loaded)
	}
}
