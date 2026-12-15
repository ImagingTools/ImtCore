// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import QtTest 1.12
import imtauthgui 1.0

TestCase {
	id: testCase
	name: "TenantContractsPage"
	when: windowShown

	Component {
		id: clientComp
		ContractsApiClient {
			property var reads: []
			function fetchContractList(tenantId, membersOnly, callback) {
				reads.push({tenant: tenantId, personal: membersOnly, respond: callback})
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
		return {client: client, page: page, state: state}
	}

	function test_managementListDeduplicatesAndKeepsPersonalResponse() {
		const ctx = build(true)
		ctx.page.__loadList()
		compare(ctx.client.reads.length, 2)
		ctx.client.reads[1].respond([
			{id: "group", name: "Group", state: "Active", memberState: "Pending", isReadOnly: true},
			{id: "auto", name: "Automatic", state: "Active", isReadOnly: true}
		], "")
		compare(ctx.page.__rows.length, 0)
		ctx.client.reads[0].respond([
			{id: "partner", name: "Partner", state: "Active", isMyTurnToSign: true},
			{id: "group", name: "Group", state: "Active"},
			{id: "auto", name: "Automatic", state: "Active"},
			{id: "otherProduct", name: "Other", state: "Draft", isReadOnly: true}
		], "")
		const rows = ctx.page.__rows
		compare(rows.length, 4)
		compare(rows[0].id, "group")
		compare(rows[0].isReadOnly, false)
		compare(rows[0].stateText, ContractTexts.contractStateText("Active"))
		compare(rows[0].answerText, "Reply needed")
		compare(rows[1].id, "partner")
		compare(rows[2].answerText, "Not required")
		compare(rows[3].isReadOnly, true)
		verify(ctx.page.hasOtherProducts)
		ctx.page.myGroupsOnly = true
		compare(ctx.page.listModel.length, 2)
	}

	function test_memberOnlyAndIgnoresOldOrganizationResponse() {
		const ctx = build(true)
		ctx.page.__loadList()
		const old = ctx.client.reads.slice()
		ctx.state.canView = false
		ctx.page.model = {m_id: "different"}
		ctx.page.__loadList()
		const now = ctx.client.reads[2]
		compare(now.tenant, "different")
		verify(now.personal)
		old[0].respond([{id: "otherOrgDraft", state: "Draft"}], "")
		old[1].respond([{id: "otherOrgGroup", state: "Active"}], "")
		compare(ctx.page.__rows.length, 0)
		now.respond([{id: "mine", state: "Active", memberState: "Accepted"}], "")
		compare(ctx.page.__rows.length, 1)
		compare(ctx.page.__rows[0].id, "mine")
		verify(ctx.page.__rows[0].isReadOnly)
		verify(!ctx.page.showCreateButton)
	}

	function test_notificationOpensAuthorizedContractOutsideFilters() {
		const ctx = build(true)
		ctx.page.myGroupsOnly = true
		ctx.page.contractToOpenId = "partner"
		ctx.page.__lastFilterText = "does not match"
		ctx.page.__loadList()
		ctx.client.reads[0].respond([{id: "partner", state: "Active"}], "")
		ctx.client.reads[1].respond([], "")
		compare(ctx.page.lastOpened, "partner")
		compare(ctx.page.listModel.length, 0)
	}
}