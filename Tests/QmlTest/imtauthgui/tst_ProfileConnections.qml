import QtQuick 2.12
import QtTest 1.12
import imtauthgui 1.0
import imtqmltest 1.0
import Acf 1.0
import imtcontrols 1.0

/**
	The organizations of the signed in user in the profile: both lists read a page at a time, the request by a code,
	the answers to the invitations, the badge of what waits, and the requests the GraphQL client sends for them.
*/
TestCase {
	id: testCase

	name: "ProfileConnections"
	when: windowShown

	// Records what the page sends; the answers are given by the test
	Component {
		id: connectionsClientComp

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

	Component {
		id: pageComp

		ProfileConnectionsPage {}
	}

	Component {
		id: viewComp

		ProfileView {
			width: 900
			height: 600
		}
	}

	Component {
		id: contractsClientComp

		QtObject {
			function fetchMyContracts(request, callback){}
		}
	}

	function init(){
		failOnWarning(/ReferenceError|TypeError/)
	}

	function createPage(client){
		let page = createTemporaryObject(pageComp, testCase, {"apiClient": client, "width": 900, "height": 600})
		verify(page)
		return page
	}

	function connection(tenantId, channel, isRemovable){
		return {"tenantId": tenantId, "tenantName": "Org " + tenantId, "userId": "u1", "userName": "Kira", "channel": channel,
			"connectedAt": "2027-02-03T10:00:00Z", "isRemovable": isRemovable}
	}

	function connections(count, first){
		let result = []
		for (let i = 0; i < count; i++)
			result.push(testCase.connection("t" + (first + i), "Code", true))
		return result
	}

	function request(id, direction){
		return {"id": id, "tenantId": "t" + id, "tenantName": "Org " + id, "userId": "u1", "userName": "Kira", "direction": direction,
			"channel": direction === "UserAsks" ? "Code" : "Invitation", "message": "Hello " + id, "status": "Pending",
			"createdAt": "2027-02-01T10:00:00Z"}
	}

	// Answers both reads of the page
	function answerReads(client, readIndex, requests, requestsTotal, connections, connectionsTotal){
		client.requestReads[readIndex].callback({"requests": requests, "totalCount": requestsTotal}, "")
		client.connectionReads[readIndex].callback({"connections": connections, "totalCount": connectionsTotal}, "")
	}

	// --- The page ---

	function test_bothListsAreReadAPageAtATime(){
		let client = createTemporaryObject(connectionsClientComp, testCase)
		let page = createPage(client)
		page.updateGui()
		compare(client.requestReads.length, 1)
		compare(client.connectionReads.length, 1)
		compare(client.requestReads[0].request, {"offset": 0, "count": 50})
		compare(client.connectionReads[0].request, {"text": "", "offset": 0, "count": 50})

		testCase.answerReads(client, 0, [testCase.request("r1", "OrganizationInvites"), testCase.request("r2", "UserAsks")], 2,
			[testCase.connection("t1", "Creation", false), testCase.connection("t2", "Contract", true)], 120)
		compare(page.requestRows.length, 2)
		compare(page.requestRows[0].kind, "invitation")
		compare(page.requestRows[0].organization, "Org r1")
		compare(page.requestRows[0].state, "Invites you")
		compare(page.requestRows[0].message, "Hello r1")
		compare(page.requestRows[0].since, "01.02.2027")
		compare(page.requestRows[1].kind, "request")
		compare(page.requestRows[1].state, "Waiting for the organization")
		compare(page.connectionRows.length, 2)
		compare(page.connectionRows[0].id, "t1")
		compare(page.connectionRows[0].channel, "Created by the organization")
		compare(page.connectionRows[0].isRemovable, false)
		compare(page.connectionRows[1].channel, "By a contract")
		compare(page.connectionRows[1].since, "03.02.2027")
		verify(!page.__loading)

		// The requests take the height of their rows; the connections below them get a title
		let title = findChild(page, "ProfileConnectionsConnectionsTitle")
		compare(title.text, "Connected: 120")
		let table = findChild(page, "ProfileConnectionsRequests")
		compare(table.height, table.headerHeight + 2 * table.itemHeight + Style.marginXS)

		// The search starts the organizations from the first page; the same search reads nothing again
		page.__connectionsOffset = 50
		page.setFilter("acme")
		compare(client.connectionReads[1].request, {"text": "acme", "offset": 0, "count": 50})
		testCase.answerReads(client, 1, [], 0, [], 0)
		page.setFilter("acme")
		compare(client.connectionReads.length, 2)
	}

	function test_aReadingWaitsForTheOneBefore(){
		let client = createTemporaryObject(connectionsClientComp, testCase)
		let page = createPage(client)
		page.updateGui()
		page.updateGui()
		compare(client.connectionReads.length, 1, "The second reading waits")
		client.connectionReads[0].callback({"connections": [], "totalCount": 0}, "")
		compare(client.connectionReads.length, 1, "until both lists are answered")
		client.requestReads[0].callback({"requests": [], "totalCount": 0}, "")
		compare(client.connectionReads.length, 2, "and then reads again")
	}

	function test_aPagePastTheEndReadsTheLastOne(){
		let client = createTemporaryObject(connectionsClientComp, testCase)
		let page = createPage(client)
		page.__connectionsOffset = 100
		page.__requestsOffset = 50
		page.updateGui()
		testCase.answerReads(client, 0, [], 3, [], 60)
		compare(client.connectionReads.length, 2)
		compare(client.connectionReads[1].request.offset, 50)
		compare(client.requestReads[1].request.offset, 0)
	}

	function test_anAnswerOfAnotherClientIsDropped(){
		let client = createTemporaryObject(connectionsClientComp, testCase)
		let other = createTemporaryObject(connectionsClientComp, testCase)
		let page = createPage(client)
		page.updateGui()
		page.apiClient = other
		testCase.answerReads(client, 0, [testCase.request("r1", "UserAsks")], 1, testCase.connections(3, 1), 3)
		compare(page.connectionRows.length, 0, "The organizations of the client before are not shown")
		compare(page.requestRows.length, 0)
	}

	function test_aFailedReadShowsNothing(){
		let client = createTemporaryObject(connectionsClientComp, testCase)
		let page = createPage(client)
		page.updateGui()
		testCase.answerReads(client, 0, [testCase.request("r1", "UserAsks")], 1, testCase.connections(2, 1), 2)
		page.updateGui()
		client.requestReads[1].callback(null, "")
		client.connectionReads[1].callback(null, "")
		compare(page.connectionRows.length, 0)
		compare(page.requestRows.length, 0)
		compare(page.__connectionsTotal, 0)
		compare(page.__requestsTotal, 0)
	}

	function test_theCommandsAreSentOneAtATime(){
		let client = createTemporaryObject(connectionsClientComp, testCase)
		let page = createPage(client)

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
		page.answerInvitation("r1", true)
		page.cancelRequest("r2")
		page.removeConnection("t1")
		compare(client.commands.length, 1)

		client.commands[0].callback({"requestId": "r9"}, "")
		verify(!page.busy)
		compare(client.connectionReads.length, 1, "The lists are read again")

		page.answerInvitation("r1", false)
		compare(client.commands[1].name, "answer")
		compare(client.commands[1].requestId, "r1")
		compare(client.commands[1].isAccepted, false)
		client.commands[1].callback(null, "The connection request is not pending")
		verify(!page.busy, "A refusal frees the page")

		page.cancelRequest("r2")
		compare(client.commands[2].name, "cancel")
		compare(client.commands[2].requestId, "r2")
		client.commands[2].callback({"success": true}, "")

		page.removeConnection("t1")
		compare(client.commands[3].name, "remove")
		compare(client.commands[3].tenantId, "t1")
	}

	// The connection to the creator is never removed: no dialog is offered for it
	function test_onlyARemovableConnectionIsOfferedForRemoval(){
		let client = createTemporaryObject(connectionsClientComp, testCase)
		let page = createPage(client)
		page.updateGui()
		testCase.answerReads(client, 0, [], 0, [testCase.connection("t1", "Creation", false), testCase.connection("t2", "Code", true)], 2)
		page.confirmRemove("t1")
		compare(ModalDialogManager.count, 0)
		page.confirmRemove("unknown")
		compare(ModalDialogManager.count, 0)
		page.confirmRemove("t2")
		compare(ModalDialogManager.count, 1)
		ModalDialogManager.closeDialog()
	}

	function test_theComponentsCompile_data(){
		return [{"tag": "imtauthgui/ProfileConnectionsPage"}, {"tag": "imtauthgui/UserConnectionsApiClient"}, {"tag": "imtauthgui/ProfileView"},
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

	// --- The profile ---

	function requestWithCount(reads, count){
		for (let i = 0; i < reads.length; i++) {
			if (reads[i].request.count === count)
				return reads[i]
		}
		return null
	}

	function test_theProfileShowsTheOrganizationsWithTheirBadge(){
		let client = createTemporaryObject(connectionsClientComp, testCase)
		let view = createTemporaryObject(viewComp, testCase.parent, {"connectionsApiClient": client,
			"contractsApiClient": createTemporaryObject(contractsClientComp, testCase)})
		verify(view)
		let pages = findChild(view, "profilePages")
		let index = pages.getIndexById("Organizations")
		verify(index >= 0, "The profile has the organizations")
		compare(client.connectionReads.length, 0, "The organizations are read when they are shown")

		// The badge asks for the count of the invitations only: the requests the user sent wait for the organizations
		let countRequest = testCase.requestWithCount(client.requestReads, 0)
		verify(countRequest !== null)
		compare(countRequest.request.toAnswerOnly, true)
		countRequest.callback({"requests": [], "totalCount": 2}, "")
		compare(pages.pagesModel.get(index).badge, "2")

		// The page shown reads its lists; the badge counts the invitations again after it
		pages.currentIndex = index
		tryVerify(function(){ return testCase.requestWithCount(client.requestReads, 50) !== null })
		let countsBefore = client.requestReads.filter(function(read){ return read.request.count === 0 }).length
		testCase.requestWithCount(client.requestReads, 50).callback({"requests": [], "totalCount": 3}, "")
		let counts = client.requestReads.filter(function(read){ return read.request.count === 0 })
		compare(counts.length, countsBefore + 1)
		counts[counts.length - 1].callback({"requests": [], "totalCount": 0}, "")
		compare(pages.pagesModel.get(index).badge, "")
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

	function test_theCommandsOfTheUser(){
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

	function test_theCommandsOfTheOrganization(){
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
