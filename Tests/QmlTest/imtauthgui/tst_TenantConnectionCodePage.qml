import QtQuick 2.12
import QtTest 1.12
import imtauthgui 1.0
import imtqmltest 1.0
import Acf 1.0
import imtcontrols 1.0

/**
	The page "How others find you": its connection code and its profile in the directory are read once
	for the changes of one round, and only while the page is shown.
*/
TestCase {
	id: testCase

	name: "TenantConnectionCodePage"
	when: windowShown

	// Counts the reads of the connection code
	Component {
		id: tenantClientComp

		QtObject {
			property int codeReads: 0

			signal connectionCodeReceived(string code, bool allowByCode)
			signal connectionCodeRegenerated(string newCode)
			signal allowConnectionsByCodeChanged(bool allow)

			function getConnectionCode(tenantId){ codeReads++ }
		}
	}

	// Counts the reads of the profile and of the roles it offers
	Component {
		id: contractsClientComp

		QtObject {
			property int profileReads: 0
			property int roleReads: 0
			property var directoryProfile: null
			property var partyRoles: []

			signal directoryProfileReceived()
			signal directoryProfileReadFailed(string message)
			signal directoryProfileSaved()
			signal commandFailed(string command, string errorMessage)

			function fetchDirectoryProfile(tenantId){ profileReads++ }
			function fetchPartyRoles(tenantId, includeArchived){ roleReads++ }
		}
	}

	Component {
		id: stateManagerComp

		QtObject {
			property bool canViewOrganizationConnectionCode: true
			property bool canEditDirectoryProfile: true
			property bool canManageOrganizationConnections: true
		}
	}

	Component {
		id: pageComp

		Item {
			id: host

			property alias page: codePage
			property var tenantClient: null
			property var contractsClient: null
			property var stateManager: null
			property var tenantModel: null

			width: 900
			height: 600

			// Made with its transports and its organization, as the editor of the organization makes it
			TenantConnectionCodePage {
				id: codePage

				stateManager: host.stateManager
				apiClient: host.tenantClient
				contractsApiClient: host.contractsClient
				model: host.tenantModel
			}
		}
	}

	function init(){
		failOnWarning(/ReferenceError|TypeError/)
	}

	function createPage(isShown){
		let tenantClient = createTemporaryObject(tenantClientComp, testCase)
		let contractsClient = createTemporaryObject(contractsClientComp, testCase)
		let host = createTemporaryObject(pageComp, testCase.parent, {"visible": isShown, "tenantClient": tenantClient,
			"contractsClient": contractsClient, "stateManager": createTemporaryObject(stateManagerComp, testCase), "tenantModel": {"m_id": "t1"}})
		verify(host)
		let page = host.page
		// The editor asks the page once more after reading the organization
		page.updateGui()
		return {"host": host, "page": page, "tenantClient": tenantClient, "contractsClient": contractsClient}
	}

	function test_theShownPageReadsOnce(){
		let made = testCase.createPage(true)
		wait(0)
		compare(made.tenantClient.codeReads, 1, "One read of the code")
		compare(made.contractsClient.profileReads, 1, "One read of the profile")
		compare(made.contractsClient.roleReads, 1, "One read of the roles")
	}

	function test_aHiddenPageReadsWhenShown(){
		let made = testCase.createPage(false)
		wait(0)
		compare(made.tenantClient.codeReads, 0)
		compare(made.contractsClient.profileReads, 0)
		compare(made.contractsClient.roleReads, 0)

		made.host.visible = true
		wait(0)
		compare(made.tenantClient.codeReads, 1)
		compare(made.contractsClient.profileReads, 1)
		compare(made.contractsClient.roleReads, 1)
	}
}
