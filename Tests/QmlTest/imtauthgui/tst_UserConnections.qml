import QtQuick 2.12
import QtTest 1.12
import imtauthgui 1.0
import imtqmltest 1.0
import Acf 1.0
import imtcontrols 1.0

/**
	The connections of users to organizations on one page with two sides: the organizations of the signed in user in its
	personal space and the users connected to an organization in its editor. Both lists are read a page at a time,
	every side sends its own commands, the organization only what its permissions allow; and the requests the GraphQL
	client sends for them.
*/
TestCase {
	id: testCase

	name: "UserConnections"
	when: windowShown

	// Records what the page of the user sends; the answers are given by the test
	Component {
		id: userClientComp

		QtObject {
			property var connectionReads: []
			property var requestReads: []
			property var commands: []

			function fetchMyConnections(request, callback){
				connectionReads.push({"request": request, "callback": callback})
			}
			function fetchMyConnectionRequests(request, callback){
				requestReads.push({"request": request, "callback": callback})
			}
			function requestConnection(connectionCode, tenantId, message, callback){
				commands.push({"name": "request", "code": connectionCode, "tenantId": tenantId, "message": message, "callback": callback})
			}
			function cancelMyConnectionRequest(requestId, callback){
				commands.push({"name": "cancel", "requestId": requestId, "callback": callback})
			}
			function answerConnectionInvitation(requestId, isAccepted, callback){
				commands.push({"name": "answer", "requestId": requestId, "isAccepted": isAccepted, "callback": callback})
			}
			function removeMyConnection(tenantId, callback){
				commands.push({"name": "remove", "tenantId": tenantId, "callback": callback})
			}
		}
	}

	// Records what the page of the organization sends
	Component {
		id: organizationClientComp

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
		id: userPageComp

		UserConnectionsPage {
			side: "User"
		}
	}

	Component {
		id: organizationPageComp

		UserConnectionsPage {
			side: "Organization"
		}
	}

	function init(){
		failOnWarning(/ReferenceError|TypeError/)
	}

	function cleanup(){
		while (ModalDialogManager.count > 0)
			ModalDialogManager.closeDialog()
		AuthorizationController.connectionCodesEnabled = true
	}

	function createUserPage(client){
		let page = createTemporaryObject(userPageComp, testCase, {"apiClient": client, "width": 900, "height": 600})
		verify(page)
		return page
	}

	function createOrganizationPage(client, tenantId, canConnect, canRemove){
		let stateManager = createTemporaryObject(stateManagerComp, testCase, {"canConnectOrganization": canConnect,
			"canRemoveOrganizationConnection": canRemove})
		let page = createTemporaryObject(organizationPageComp, testCase, {"apiClient": client, "tenantId": tenantId, "stateManager": stateManager,
			"width": 900, "height": 600})
		verify(page)
		return page
	}

	function connection(tenantId, userId, channel, isRemovable){
		return {"tenantId": tenantId, "tenantName": "Org " + tenantId, "userId": userId, "userName": "User " + userId, "channel": channel,
			"connectedAt": "2027-02-03T10:00:00Z", "isRemovable": isRemovable}
	}

	function connections(count, first){
		let result = []
		for (let i = 0; i < count; i++)
			result.push(testCase.connection("t" + (first + i), "u1", "Code", true))
		return result
	}

	function request(id, direction, userName){
		return {"id": id, "tenantId": "t" + id, "tenantName": "Org " + id, "userId": direction === "UserAsks" ? "u" + id : "", "userName": userName,
			"direction": direction, "channel": direction === "UserAsks" ? "Code" : "Invitation", "message": "Hello " + id, "status": "Pending",
			"createdAt": "2027-02-01T10:00:00Z"}
	}

	// Answers both reads of the page
	function answerReads(client, readIndex, requests, requestsTotal, connections, connectionsTotal){
		client.requestReads[readIndex].callback({"requests": requests, "totalCount": requestsTotal}, "")
		client.connectionReads[readIndex].callback({"connections": connections, "totalCount": connectionsTotal}, "")
	}

	// --- The side of the user ---

	function test_theUserReadsItsOrganizations(){
		let client = createTemporaryObject(userClientComp, testCase)
		let page = testCase.createUserPage(client)
		page.updateGui()
		compare(client.requestReads.length, 1)
		compare(client.connectionReads.length, 1)
		compare(client.requestReads[0].request, {"text": "", "offset": 0, "count": 50})
		compare(client.connectionReads[0].request, {"text": "", "offset": 0, "count": 50})

		testCase.answerReads(client, 0, [testCase.request("r1", "OrganizationInvites", ""), testCase.request("r2", "UserAsks", "Kira")], 2,
			[testCase.connection("t1", "u1", "Creation", false), testCase.connection("t2", "u1", "Contract", true)], 120)
		compare(page.requestRows.length, 2)
		compare(page.requestRows[0].toAnswer, true, "The user answers the invitations")
		compare(page.requestRows[0].organization, "Org r1")
		compare(page.requestRows[0].state, "Invites you")
		compare(page.requestRows[0].message, "Hello r1")
		compare(page.requestRows[0].since, "01.02.2027")
		compare(page.requestRows[1].toAnswer, false, "and waits for the organizations")
		compare(page.requestRows[1].state, "Waiting for the organization")
		compare(page.connectionRows.length, 2)
		compare(page.connectionRows[0].id, "t1", "A connection of the user is its organization")
		compare(page.connectionRows[0].organization, "Org t1")
		compare(page.connectionRows[0].channel, "Created by the organization")
		compare(page.connectionRows[0].isRemovable, false)
		compare(page.connectionRows[1].channel, "By a contract")
		compare(page.connectionRows[1].since, "03.02.2027")
		verify(!page.__loading)

		// The requests take the height of their rows; the connections below them get a title
		compare(findChild(page, "ConnectionsConnectionsTitle").text, "Connected: 120")
		let table = findChild(page, "ConnectionsRequests")
		compare(table.height, table.headerHeight + 2 * table.itemHeight + Style.marginXS)
		compare(findChild(page, "ConnectionsAddButton").text, "Connect to an organization")

		// The search starts the lists from the first page; the same search reads nothing again
		page.__connectionsOffset = 50
		page.setFilter("acme")
		compare(client.connectionReads[1].request, {"text": "acme", "offset": 0, "count": 50})
		testCase.answerReads(client, 1, [], 0, [], 0)
		page.setFilter("acme")
		compare(client.connectionReads.length, 2)
	}

	// The answer of an organization, told by a notification, is read at once; the notifications of the organizations are not
	function test_theUserReadsANotifiedAnswerAtOnce(){
		let client = createTemporaryObject(userClientComp, testCase)
		// Only a shown page reads: the test case itself is not
		let page = createTemporaryObject(userPageComp, testCase.parent, {"apiClient": client, "width": 900, "height": 600})
		wait(0)
		compare(client.connectionReads.length, 1, "The shown page reads once")
		testCase.answerReads(client, 0, [testCase.request("r2", "UserAsks", "Kira")], 1, [], 0)

		Events.sendEvent("NotificationsReceived", [{"typeId": "imtauth.UserConnectionRequested", "subjectTypeId": "UserConnectionRequest", "subjectId": "r9"}])
		wait(0)
		compare(client.connectionReads.length, 1, "A notification of an organization is not read")

		Events.sendEvent("NotificationsReceived", [{"typeId": "imtauth.UserConnectionRequestAccepted", "subjectTypeId": "MyConnection", "subjectId": "tr2"}])
		wait(0)
		compare(client.connectionReads.length, 2, "The answer of the organization is read")
		compare(client.requestReads.length, 2)
	}

	// A request of a user, told by a notification, is read at once by the organization
	function test_theOrganizationReadsANotifiedRequestAtOnce(){
		let client = createTemporaryObject(organizationClientComp, testCase)
		let stateManager = createTemporaryObject(stateManagerComp, testCase, {"canConnectOrganization": true, "canRemoveOrganizationConnection": true})
		let page = createTemporaryObject(organizationPageComp, testCase.parent, {"apiClient": client, "tenantId": "t1", "stateManager": stateManager,
			"width": 900, "height": 600})
		wait(0)
		compare(client.connectionReads.length, 1, "The shown page reads once")
		testCase.answerReads(client, 0, [], 0, [], 0)

		Events.sendEvent("NotificationsReceived", [{"typeId": "imtauth.UserConnectionInvited", "subjectTypeId": "MyConnection", "subjectId": "t1"}])
		wait(0)
		compare(client.connectionReads.length, 1, "A notification of a user is not read")

		Events.sendEvent("NotificationsReceived", [{"typeId": "imtauth.UserConnectionRequested", "subjectTypeId": "UserConnectionRequest", "subjectId": "r1"}])
		wait(0)
		compare(client.connectionReads.length, 2, "The request is read")
	}

	function test_aReadingWaitsForTheOneBefore(){
		let client = createTemporaryObject(userClientComp, testCase)
		let page = testCase.createUserPage(client)
		page.updateGui()
		page.updateGui()
		compare(client.connectionReads.length, 1, "The second reading waits")
		client.connectionReads[0].callback({"connections": [], "totalCount": 0}, "")
		compare(client.connectionReads.length, 1, "until both lists are answered")
		client.requestReads[0].callback({"requests": [], "totalCount": 0}, "")
		compare(client.connectionReads.length, 2, "and then reads again")
	}

	function test_aPagePastTheEndReadsTheLastOne(){
		let client = createTemporaryObject(userClientComp, testCase)
		let page = testCase.createUserPage(client)
		page.__connectionsOffset = 100
		page.__requestsOffset = 50
		page.updateGui()
		testCase.answerReads(client, 0, [], 3, [], 60)
		compare(client.connectionReads.length, 2)
		compare(client.connectionReads[1].request.offset, 50)
		compare(client.requestReads[1].request.offset, 0)
	}

	function test_anAnswerOfAnotherClientIsDropped(){
		let client = createTemporaryObject(userClientComp, testCase)
		let other = createTemporaryObject(userClientComp, testCase)
		let page = testCase.createUserPage(client)
		page.updateGui()
		page.apiClient = other
		testCase.answerReads(client, 0, [testCase.request("r1", "UserAsks", "Kira")], 1, testCase.connections(3, 1), 3)
		compare(page.connectionRows.length, 0, "The organizations of the client before are not shown")
		compare(page.requestRows.length, 0)
	}

	function test_aFailedReadShowsNothing(){
		let client = createTemporaryObject(userClientComp, testCase)
		let page = testCase.createUserPage(client)
		page.updateGui()
		testCase.answerReads(client, 0, [testCase.request("r1", "UserAsks", "Kira")], 1, testCase.connections(2, 1), 2)
		page.updateGui()
		client.requestReads[1].callback(null, "")
		client.connectionReads[1].callback(null, "")
		compare(page.connectionRows.length, 0)
		compare(page.requestRows.length, 0)
		compare(page.__connectionsTotal, 0)
		compare(page.__requestsTotal, 0)
	}

	function test_theCommandsOfTheUserAreSentOneAtATime(){
		let client = createTemporaryObject(userClientComp, testCase)
		let page = testCase.createUserPage(client)

		// A code is needed; the code and the message are trimmed, no organization is sent
		page.requestConnection("  ", "Hi")
		compare(client.commands.length, 0)
		page.requestConnection(" ALPHA ", " Hello ")
		compare(client.commands.length, 1)
		compare(client.commands[0].name, "request")
		compare(client.commands[0].code, "ALPHA")
		compare(client.commands[0].tenantId, "")
		compare(client.commands[0].message, "Hello")
		verify(page.busy)

		// Another command waits for the first
		page.answer("r1", true)
		page.withdraw("r2")
		page.removeConnection("t1")
		compare(client.commands.length, 1)

		client.commands[0].callback({"requestId": "r9"}, "")
		verify(!page.busy)
		compare(client.connectionReads.length, 1, "The lists are read again")

		page.answer("r1", false)
		compare(client.commands[1].name, "answer")
		compare(client.commands[1].requestId, "r1")
		compare(client.commands[1].isAccepted, false)
		client.commands[1].callback(null, "The connection request is not pending")
		verify(!page.busy, "A refusal frees the page")

		page.withdraw("r2")
		compare(client.commands[2].name, "cancel")
		compare(client.commands[2].requestId, "r2")
		client.commands[2].callback({"success": true}, "")

		page.removeConnection("t1")
		compare(client.commands[3].name, "remove")
		compare(client.commands[3].tenantId, "t1")
		client.commands[3].callback({"success": true}, "")

		// The user invites nobody
		page.invite("kira", "")
		compare(client.commands.length, 4)
	}

	// The connection to the creator is never removed: no dialog is offered for it
	function test_onlyARemovableConnectionIsOfferedForRemoval(){
		let client = createTemporaryObject(userClientComp, testCase)
		let page = testCase.createUserPage(client)
		page.updateGui()
		testCase.answerReads(client, 0, [], 0, [testCase.connection("t1", "u1", "Creation", false), testCase.connection("t2", "u1", "Code", true)], 2)
		page.confirmRemove("t1")
		compare(ModalDialogManager.count, 0)
		page.confirmRemove("unknown")
		compare(ModalDialogManager.count, 0)
		page.confirmRemove("t2")
		compare(ModalDialogManager.count, 1)
	}

	// --- The side of the organization ---

	function test_bothListsOfTheOrganizationAreRead(){
		let client = createTemporaryObject(organizationClientComp, testCase)
		let page = testCase.createOrganizationPage(client, "t1", true, true)
		page.updateGui()
		compare(client.requestReads.length, 1)
		compare(client.requestReads[0].tenantId, "t1")
		compare(client.requestReads[0].request, {"text": "", "offset": 0, "count": 50})
		compare(client.connectionReads[0].tenantId, "t1")
		compare(client.connectionReads[0].request, {"text": "", "offset": 0, "count": 50})

		testCase.answerReads(client, 0, [testCase.request("r1", "UserAsks", "Kira"), testCase.request("r2", "OrganizationInvites", "eva@example.test")], 2,
			[testCase.connection("t1", "u5", "Creation", false), testCase.connection("t1", "u6", "Invitation", true)], 2)
		compare(page.requestRows[0].toAnswer, true, "The organization answers the requests")
		compare(page.requestRows[0].user, "Kira")
		compare(page.requestRows[0].state, "Asks to connect")
		compare(page.requestRows[1].toAnswer, false, "and waits for its invitations")
		compare(page.requestRows[1].user, "eva@example.test", "An invitation not accepted names its identifier")
		compare(page.requestRows[1].state, "Invited, waiting for the user")
		compare(page.connectionRows[0].id, "u5", "A connection of the organization is its user")
		compare(page.connectionRows[0].user, "User u5")
		compare(page.connectionRows[0].channel, "Created by the organization")
		compare(page.connectionRows[1].channel, "By an invitation")
		compare(findChild(page, "ConnectionsConnectionsTitle").text, "Connected: 2")
		let table = findChild(page, "ConnectionsRequests")
		compare(table.height, table.headerHeight + 2 * table.itemHeight + Style.marginXS, "The requests take the height of their rows")
		compare(findChild(page, "ConnectionsAddButton").text, "Invite a user")

		// The search starts both lists from the first page
		page.__requestsOffset = 50
		page.__connectionsOffset = 100
		page.setFilter("ki")
		compare(client.requestReads[1].request, {"text": "ki", "offset": 0, "count": 50})
		compare(client.connectionReads[1].request, {"text": "ki", "offset": 0, "count": 50})
	}

	function test_noOrganizationReadsNothing(){
		let client = createTemporaryObject(organizationClientComp, testCase)
		let page = testCase.createOrganizationPage(client, "", true, true)
		page.updateGui()
		compare(client.connectionReads.length, 0)
	}

	// Another organization shown drops the answers for the one before and starts from the first pages
	function test_anotherOrganizationStartsAgain(){
		let client = createTemporaryObject(organizationClientComp, testCase)
		let page = testCase.createOrganizationPage(client, "t1", true, true)
		page.updateGui()
		page.__connectionsOffset = 50
		page.tenantId = "t2"
		compare(page.__connectionsOffset, 0)
		testCase.answerReads(client, 0, [], 0, [testCase.connection("t1", "u1", "Code", true)], 1)
		compare(page.connectionRows.length, 0, "The users of the organization before are not shown")
		page.updateGui()
		compare(client.connectionReads.length, 2, "The organization before does not hold the reading")
		compare(client.connectionReads[1].tenantId, "t2")
	}

	function test_theCommandsOfTheOrganization(){
		let client = createTemporaryObject(organizationClientComp, testCase)
		let page = testCase.createOrganizationPage(client, "t1", true, true)

		page.invite("   ", "")
		compare(client.commands.length, 0, "A login or an e-mail is needed")
		page.invite(" kira ", " Join us ")
		compare(client.commands[0].name, "invite")
		compare(client.commands[0].tenantId, "t1")
		compare(client.commands[0].identifier, "kira")
		compare(client.commands[0].message, "Join us")
		verify(page.busy)
		page.answer("r1", true)
		compare(client.commands.length, 1, "Another command waits for the first")

		// A pending invitation gives no request: it is not an error
		client.commands[0].callback({"requestId": ""}, "")
		verify(!page.busy)
		compare(client.connectionReads.length, 1, "The lists are read again")

		page.answer("r1", true)
		compare(client.commands[1].name, "answer")
		compare(client.commands[1].requestId, "r1")
		compare(client.commands[1].isApproved, true)
		client.commands[1].callback(null, "The connection request is not pending")
		verify(!page.busy)

		page.withdraw("r2")
		compare(client.commands[2].name, "cancel")
		compare(client.commands[2].requestId, "r2")
		client.commands[2].callback({"success": true}, "")

		page.removeConnection("u6")
		compare(client.commands[3].name, "remove")
		compare(client.commands[3].userId, "u6")
		client.commands[3].callback({"success": true}, "")

		// The organization sends no request by a code and proposes no contract
		page.requestConnection("ALPHA", "")
		page.proposeContract("t1", "Supply", "", "")
		compare(client.commands.length, 4)
		verify(!page.canPropose)
	}

	// The page sends nothing the permissions do not allow; the server checks them again
	function test_thePermissionsLimitTheCommands(){
		let client = createTemporaryObject(organizationClientComp, testCase)
		let viewer = testCase.createOrganizationPage(client, "t1", false, false)
		viewer.invite("kira", "")
		viewer.answer("r1", true)
		viewer.withdraw("r2")
		viewer.removeConnection("u6")
		viewer.openAddDialog()
		compare(client.commands.length, 0)
		compare(ModalDialogManager.count, 0)
		verify(!findChild(viewer, "ConnectionsAddButton").visible)

		let connector = testCase.createOrganizationPage(client, "t1", true, false)
		connector.removeConnection("u6")
		compare(client.commands.length, 0, "Connecting does not allow removing")
		connector.answer("r1", false)
		compare(client.commands.length, 1)
	}

	function test_withoutConnectionCodesTheUserAsksNoOrganization(){
		AuthorizationController.connectionCodesEnabled = false
		let userPage = testCase.createUserPage(createTemporaryObject(userClientComp, testCase))
		verify(!userPage.canAdd)
		verify(!findChild(userPage, "ConnectionsAddButton").visible)
		userPage.openAddDialog()
		compare(ModalDialogManager.count, 0)
		verify(userPage.canConnect, "The invitations are still answered")

		let organizationPage = testCase.createOrganizationPage(createTemporaryObject(organizationClientComp, testCase), "t1", true, true)
		verify(organizationPage.canAdd, "An invitation needs no code")
		organizationPage.openAddDialog()
		compare(ModalDialogManager.count, 1)
	}

	function test_onlyARemovableUserIsOfferedForRemoval(){
		let client = createTemporaryObject(organizationClientComp, testCase)
		let page = testCase.createOrganizationPage(client, "t1", true, true)
		page.updateGui()
		testCase.answerReads(client, 0, [], 0, [testCase.connection("t1", "u5", "Creation", false), testCase.connection("t1", "u6", "Code", true)], 2)
		page.confirmRemove("u5")
		compare(ModalDialogManager.count, 0)
		page.confirmRemove("u6")
		compare(ModalDialogManager.count, 1)
	}

	function test_theComponentsCompile_data(){
		return [{"tag": "imtauthgui/UserConnectionsPage"}, {"tag": "imtauthgui/UserConnectionsApiClient"},
			{"tag": "imtauthgui/TenantEditor"}, {"tag": "imtauthgui/OrganizationEditorDialog"},
			{"tag": "imtguigql/GqlBasedUserConnectionsApiClient"}]
	}

	function test_theComponentsCompile(data){
		let component = Qt.createComponent("qrc:/qml/" + data.tag + ".qml")
		compare(component.status, Component.Ready, component.errorString())
	}

	// The abstract client answers every call with an error
	function test_theAbstractClientFails(){
		let component = Qt.createComponent("qrc:/qml/imtauthgui/UserConnectionsApiClient.qml")
		let client = createTemporaryObject(component, testCase)
		let answer = null
		client.removeUserConnection("t1", "u1", function(data, errorText){
			answer = {"data": data, "errorText": errorText}
		})
		compare(answer.data, null)
		verify(answer.errorText !== "")
	}

	// --- The requests of the GraphQL client ---

	function createGqlClient(){
		let component = Qt.createComponent("qrc:/qml/imtguigql/GqlBasedUserConnectionsApiClient.qml")
		compare(component.status, Component.Ready, component.errorString())
		let client = createTemporaryObject(component, testCase)
		verify(client !== null)
		GqlTestTransport.reset()
		return client
	}

	function sendAndWait(send){
		let answer = null
		send(function(data, errorText){
			answer = {"data": data, "errorText": errorText}
		})
		tryVerify(function(){ return answer !== null })
		let request = GqlTestTransport.parseLastRequest()
		verify(request.parsed, "server-side parser rejected: " + GqlTestTransport.lastRequestBody)
		return {"answer": answer, "request": request}
	}

	function test_theListsOfTheUser(){
		let client = testCase.createGqlClient()
		GqlTestTransport.responseBody = '{"data":{"GetMyConnections":{"connections":[{"tenantId":"t1","tenantName":"Acme","userId":"u1","channel":"Creation","isRemovable":false}],"totalCount":7}}}'
		let result = testCase.sendAndWait(function(done){ client.fetchMyConnections({"text": "ac", "offset": 50, "count": 50}, done) })
		compare(result.request.commandId, "GetMyConnections")
		compare(result.request.params.input.text, "ac")
		compare(result.request.params.input.offset, 50)
		compare(result.request.params.input.count, 50)
		compare(result.answer.data.totalCount, 7)
		compare(result.answer.data.connections[0].tenantName, "Acme")
		compare(result.answer.data.connections[0].isRemovable, false)

		GqlTestTransport.responseBody = '{"data":{"GetMyConnectionRequests":{"requests":[{"id":"r1","tenantId":"t1","direction":"OrganizationInvites","status":"Pending"}],"totalCount":1}}}'
		result = testCase.sendAndWait(function(done){ client.fetchMyConnectionRequests({"count": 0, "toAnswerOnly": true}, done) })
		compare(result.request.commandId, "GetMyConnectionRequests")
		compare(result.request.params.input.count, 0)
		compare(result.request.params.input.toAnswerOnly, true)
		compare(result.request.params.input.offset, 0)
		compare(result.answer.data.requests[0].direction, "OrganizationInvites")
	}

	// Only the code or only the organization is sent
	function test_theRequestOfTheUser(){
		let client = testCase.createGqlClient()
		GqlTestTransport.responseBody = '{"data":{"RequestConnection":{"requestId":"r5"}}}'
		let result = testCase.sendAndWait(function(done){ client.requestConnection("ALPHA", "", "Hello", done) })
		compare(result.request.commandId, "RequestConnection")
		compare(result.request.params.input.connectionCode, "ALPHA")
		compare(result.request.params.input.message, "Hello")
		compare(result.request.params.input.tenantId, undefined)
		compare(result.answer.data.requestId, "r5")

		result = testCase.sendAndWait(function(done){ client.requestConnection("", "t2", "", done) })
		compare(result.request.params.input.tenantId, "t2")
		compare(result.request.params.input.connectionCode, undefined)

		GqlTestTransport.responseBody = '{"data":{"RequestConnection":{"errorMessage":"No organization connects by this code"}}}'
		result = testCase.sendAndWait(function(done){ client.requestConnection("NONE", "", "", done) })
		compare(result.answer.data, null)
		compare(result.answer.errorText, "No organization connects by this code")
	}

	function test_theCommandsOfTheUserOverGql(){
		let client = testCase.createGqlClient()
		GqlTestTransport.responseBody = '{"data":{"AnswerConnectionInvitation":{"success":true}}}'
		let result = testCase.sendAndWait(function(done){ client.answerConnectionInvitation("r1", true, done) })
		compare(result.request.commandId, "AnswerConnectionInvitation")
		compare(result.request.params.input.requestId, "r1")
		compare(result.request.params.input.isAccepted, true)
		compare(result.answer.data.success, true)

		GqlTestTransport.responseBody = '{"data":{"CancelMyConnectionRequest":{"success":true}}}'
		result = testCase.sendAndWait(function(done){ client.cancelMyConnectionRequest("r2", done) })
		compare(result.request.commandId, "CancelMyConnectionRequest")
		compare(result.request.params.input.requestId, "r2")

		// A refusal of the server is an error
		GqlTestTransport.responseBody = '{"data":{"RemoveMyConnection":{"success":false,"errorMessage":"The organization created the user: the connection stays"}}}'
		result = testCase.sendAndWait(function(done){ client.removeMyConnection("t1", done) })
		compare(result.request.commandId, "RemoveMyConnection")
		compare(result.request.params.input.tenantId, "t1")
		compare(result.answer.data, null)
		compare(result.answer.errorText, "The organization created the user: the connection stays")
	}

	function test_theCommandsOfTheOrganizationOverGql(){
		let client = testCase.createGqlClient()
		GqlTestTransport.responseBody = '{"data":{"GetUserConnections":{"connections":[],"totalCount":0}}}'
		let result = testCase.sendAndWait(function(done){ client.fetchUserConnections("t1", {"text": "ki"}, done) })
		compare(result.request.commandId, "GetUserConnections")
		compare(result.request.params.input.tenantId, "t1")
		compare(result.request.params.input.text, "ki")
		compare(result.request.params.input.count, 50)

		GqlTestTransport.responseBody = '{"data":{"GetUserConnectionRequests":{"requests":[],"totalCount":0}}}'
		result = testCase.sendAndWait(function(done){ client.fetchUserConnectionRequests("t1", {"offset": 50, "count": 50}, done) })
		compare(result.request.commandId, "GetUserConnectionRequests")
		compare(result.request.params.input.offset, 50)
		compare(result.request.params.input.toAnswerOnly, false)
		result = testCase.sendAndWait(function(done){ client.fetchUserConnectionRequests("t1", {"toAnswerOnly": true, "count": 0}, done) })
		compare(result.request.params.input.toAnswerOnly, true)

		// An invitation pending already gives no request
		GqlTestTransport.responseBody = '{"data":{"InviteUserConnection":{}}}'
		result = testCase.sendAndWait(function(done){ client.inviteUserConnection("t1", "kira@example.test", "Join us", done) })
		compare(result.request.commandId, "InviteUserConnection")
		compare(result.request.params.input.identifier, "kira@example.test")
		compare(result.request.params.input.message, "Join us")
		compare(result.answer.data.requestId, "")

		GqlTestTransport.responseBody = '{"data":{"AnswerUserConnectionRequest":{"success":true}}}'
		result = testCase.sendAndWait(function(done){ client.answerUserConnectionRequest("t1", "r1", false, done) })
		compare(result.request.commandId, "AnswerUserConnectionRequest")
		compare(result.request.params.input.requestId, "r1")
		compare(result.request.params.input.isApproved, false)

		GqlTestTransport.responseBody = '{"data":{"CancelUserConnectionInvitation":{"success":true}}}'
		result = testCase.sendAndWait(function(done){ client.cancelUserConnectionInvitation("t1", "r2", done) })
		compare(result.request.commandId, "CancelUserConnectionInvitation")
		compare(result.request.params.input.requestId, "r2")

		GqlTestTransport.responseBody = '{"data":{"RemoveUserConnection":{"success":true}}}'
		result = testCase.sendAndWait(function(done){ client.removeUserConnection("t1", "u7", done) })
		compare(result.request.commandId, "RemoveUserConnection")
		compare(result.request.params.input.tenantId, "t1")
		compare(result.request.params.input.userId, "u7")
	}
}
