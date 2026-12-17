import QtQuick 2.12
import QtTest 1.12
import imtauthgui 1.0
import imtqmltest 1.0
import Acf 1.0
import imtcontrols 1.0

/**
	The users connected to an organization in its editor: both lists read a page at a time for the organization shown,
	the invitations by a login or an e-mail, the answers to the requests and what the permissions allow.
*/
TestCase {
	id: testCase

	name: "TenantUserConnections"
	when: windowShown

	// Records what the page sends; the answers are given by the test
	Component {
		id: connectionsClientComp

		QtObject {
			property var connectionReads: []
			property var requestReads: []
			property var commands: []

			function fetchUserConnections(tenantId, request, callback){
				connectionReads.push({"tenantId": tenantId, "request": request, "callback": callback})
			}
			function fetchUserConnectionRequests(tenantId, request, callback){
				requestReads.push({"tenantId": tenantId, "request": request, "callback": callback})
			}
			function inviteUserConnection(tenantId, identifier, message, callback){
				commands.push({"name": "invite", "tenantId": tenantId, "identifier": identifier, "message": message, "callback": callback})
			}
			function answerUserConnectionRequest(tenantId, requestId, isApproved, callback){
				commands.push({"name": "answer", "tenantId": tenantId, "requestId": requestId, "isApproved": isApproved, "callback": callback})
			}
			function cancelUserConnectionInvitation(tenantId, requestId, callback){
				commands.push({"name": "cancel", "tenantId": tenantId, "requestId": requestId, "callback": callback})
			}
			function removeUserConnection(tenantId, userId, callback){
				commands.push({"name": "remove", "tenantId": tenantId, "userId": userId, "callback": callback})
			}
		}
	}

	// The permissions of the member viewing the organization
	Component {
		id: stateManagerComp

		QtObject {
			property bool canConnectOrganization: true
			property bool canRemoveOrganizationConnection: true
		}
	}

	Component {
		id: pageComp

		TenantUserConnectionsPage {}
	}

	function init(){
		failOnWarning(/ReferenceError|TypeError/)
	}

	function createPage(client, tenantId, canConnect, canRemove){
		let stateManager = createTemporaryObject(stateManagerComp, testCase, {"canConnectOrganization": canConnect,
			"canRemoveOrganizationConnection": canRemove})
		let page = createTemporaryObject(pageComp, testCase, {"apiClient": client, "tenantId": tenantId, "stateManager": stateManager,
			"width": 900, "height": 600})
		verify(page)
		return page
	}

	function connection(userId, channel, isRemovable){
		return {"tenantId": "t1", "tenantName": "Acme", "userId": userId, "userName": "User " + userId, "channel": channel,
			"connectedAt": "2027-02-03T10:00:00Z", "isRemovable": isRemovable}
	}

	function request(id, direction, userName){
		return {"id": id, "tenantId": "t1", "tenantName": "Acme", "userId": direction === "UserAsks" ? "u" + id : "", "userName": userName,
			"direction": direction, "channel": direction === "UserAsks" ? "Directory" : "Invitation", "message": "", "status": "Pending",
			"createdAt": "2027-02-01T10:00:00Z"}
	}

	function answerReads(client, readIndex, requests, requestsTotal, connections, connectionsTotal){
		client.requestReads[readIndex].callback({"requests": requests, "totalCount": requestsTotal}, "")
		client.connectionReads[readIndex].callback({"connections": connections, "totalCount": connectionsTotal}, "")
	}

	function test_bothListsOfTheOrganizationAreRead(){
		let client = createTemporaryObject(connectionsClientComp, testCase)
		let page = createPage(client, "t1", true, true)
		page.updateGui()
		compare(client.requestReads.length, 1)
		compare(client.requestReads[0].tenantId, "t1")
		compare(client.requestReads[0].request, {"text": "", "offset": 0, "count": 50})
		compare(client.connectionReads[0].tenantId, "t1")
		compare(client.connectionReads[0].request, {"text": "", "offset": 0, "count": 50})

		testCase.answerReads(client, 0, [testCase.request("r1", "UserAsks", "Kira"), testCase.request("r2", "OrganizationInvites", "eva@example.test")], 2,
			[testCase.connection("u5", "Creation", false), testCase.connection("u6", "Invitation", true)], 2)
		compare(page.requestRows[0].kind, "request")
		compare(page.requestRows[0].user, "Kira")
		compare(page.requestRows[0].state, "Asks to connect")
		compare(page.requestRows[1].kind, "invitation")
		compare(page.requestRows[1].user, "eva@example.test", "An invitation not accepted names its identifier")
		compare(page.requestRows[1].state, "Invited, waiting for the user")
		compare(page.connectionRows[0].id, "u5")
		compare(page.connectionRows[0].user, "User u5")
		compare(page.connectionRows[0].channel, "Created by the organization")
		compare(page.connectionRows[1].channel, "By an invitation")
		let title = findChild(page, "TenantUserConnectionsConnectionsTitle")
		compare(title.text, "Connected: 2")
		let table = findChild(page, "TenantUserConnectionsRequests")
		compare(table.height, table.headerHeight + 2 * table.itemHeight + Style.marginXS, "The requests take the height of their rows")

		// The search starts both lists from the first page
		page.__requestsOffset = 50
		page.__connectionsOffset = 100
		page.setFilter("ki")
		compare(client.requestReads[1].request, {"text": "ki", "offset": 0, "count": 50})
		compare(client.connectionReads[1].request, {"text": "ki", "offset": 0, "count": 50})
	}

	function test_noOrganizationReadsNothing(){
		let client = createTemporaryObject(connectionsClientComp, testCase)
		let page = createPage(client, "", true, true)
		page.updateGui()
		compare(client.connectionReads.length, 0)
	}

	// Another organization shown drops the answers for the one before and starts from the first pages
	function test_anotherOrganizationStartsAgain(){
		let client = createTemporaryObject(connectionsClientComp, testCase)
		let page = createPage(client, "t1", true, true)
		page.updateGui()
		page.__connectionsOffset = 50
		page.tenantId = "t2"
		compare(page.__connectionsOffset, 0)
		testCase.answerReads(client, 0, [], 0, [testCase.connection("u1", "Code", true)], 1)
		compare(page.connectionRows.length, 0, "The users of the organization before are not shown")
		page.updateGui()
		compare(client.connectionReads.length, 2, "The organization before does not hold the reading")
		compare(client.connectionReads[1].tenantId, "t2")
	}

	function test_theCommandsOfTheOrganization(){
		let client = createTemporaryObject(connectionsClientComp, testCase)
		let page = createPage(client, "t1", true, true)

		page.invite("   ", "")
		compare(client.commands.length, 0, "A login or an e-mail is needed")
		page.invite(" kira ", " Join us ")
		compare(client.commands[0].name, "invite")
		compare(client.commands[0].tenantId, "t1")
		compare(client.commands[0].identifier, "kira")
		compare(client.commands[0].message, "Join us")
		verify(page.busy)
		page.answerRequest("r1", true)
		compare(client.commands.length, 1, "Another command waits for the first")

		// A pending invitation gives no request: it is not an error
		client.commands[0].callback({"requestId": ""}, "")
		verify(!page.busy)
		compare(client.connectionReads.length, 1, "The lists are read again")

		page.answerRequest("r1", true)
		compare(client.commands[1].name, "answer")
		compare(client.commands[1].requestId, "r1")
		compare(client.commands[1].isApproved, true)
		client.commands[1].callback(null, "The connection request is not pending")
		verify(!page.busy)

		page.cancelInvitation("r2")
		compare(client.commands[2].name, "cancel")
		compare(client.commands[2].requestId, "r2")
		client.commands[2].callback({"success": true}, "")

		page.removeConnection("u6")
		compare(client.commands[3].name, "remove")
		compare(client.commands[3].userId, "u6")
	}

	// The page sends nothing the permissions do not allow; the server checks them again
	function test_thePermissionsLimitTheCommands(){
		let client = createTemporaryObject(connectionsClientComp, testCase)
		let viewer = createPage(client, "t1", false, false)
		viewer.invite("kira", "")
		viewer.answerRequest("r1", true)
		viewer.cancelInvitation("r2")
		viewer.removeConnection("u6")
		viewer.openInviteDialog()
		compare(client.commands.length, 0)
		compare(ModalDialogManager.count, 0)

		let connector = createPage(client, "t1", true, false)
		connector.removeConnection("u6")
		compare(client.commands.length, 0, "Connecting does not allow removing")
		connector.answerRequest("r1", false)
		compare(client.commands.length, 1)
	}

	// The connection to the creator is never removed: no dialog is offered for it
	function test_onlyARemovableConnectionIsOfferedForRemoval(){
		let client = createTemporaryObject(connectionsClientComp, testCase)
		let page = createPage(client, "t1", true, true)
		page.updateGui()
		testCase.answerReads(client, 0, [], 0, [testCase.connection("u5", "Creation", false), testCase.connection("u6", "Code", true)], 2)
		page.confirmRemove("u5")
		compare(ModalDialogManager.count, 0)
		page.confirmRemove("u6")
		compare(ModalDialogManager.count, 1)
		ModalDialogManager.closeDialog()
	}

	function test_theComponentsCompile_data(){
		return [{"tag": "TenantUserConnectionsPage"}, {"tag": "TenantEditor"}, {"tag": "OrganizationEditorDialog"}]
	}

	function test_theComponentsCompile(data){
		let component = Qt.createComponent("qrc:/qml/imtauthgui/" + data.tag + ".qml")
		compare(component.status, Component.Ready, component.errorString())
	}
}
