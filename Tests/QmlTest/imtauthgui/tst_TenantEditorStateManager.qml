import QtQuick 2.12
import QtTest 1.12
import imtauthgui 1.0
import imtauthTenantsSdl 1.0

TestCase {
	id: testCase
	name: "TenantEditorStateManager"

	Component {
		id: stateManagerComp

		TenantEditorStateManager {
		}
	}

	Component {
		id: tenantComp

		TenantData {
			m_id: "tenant-id"
			m_ownerId: "owner-id"
			m_creatorId: "creator-id"
		}
	}

	function test_theServerDecidesWhoSwitchesTheOrganization_data(){
		return [
			{tag: "system administrator", userId: "admin-id", answer: true, expected: true},
			{tag: "member", userId: "member-id", answer: false, expected: false},
			{tag: "owner", userId: "owner-id", answer: true, expected: true},
			{tag: "not told", userId: "owner-id", answer: undefined, expected: false}
		]
	}

	function test_theServerDecidesWhoSwitchesTheOrganization(data){
		let tenant = createTemporaryObject(tenantComp, testCase, {"m_currentUserId": data.userId})
		if (data.answer !== undefined){
			tenant.m_canSwitchOrganizationActive = data.answer
		}

		let stateManager = createTemporaryObject(stateManagerComp, testCase, {"tenantData": tenant})
		compare(stateManager.canSwitchOrganizationActive, data.expected)
	}
}
