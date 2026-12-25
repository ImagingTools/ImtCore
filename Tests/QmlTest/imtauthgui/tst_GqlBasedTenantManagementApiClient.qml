import QtQuick 2.12
import QtTest 1.12
import Acf 1.0
import imtcontrols 1.0
import imtauthgui 1.0
import imtqmltest 1.0

TestCase {
	id: testCase

	name: "GqlBasedTenantManagementApiClient"
	when: windowShown

	Component {
		id: clientComp

		GqlBasedTenantManagementApiClient {
		}
	}

	Component {
		id: spyComp

		SignalSpy {
		}
	}

	property var registeredQueries: []

	function onRegisterSubscription(parameters){
		testCase.registeredQueries.push(parameters && parameters["Client"] ? String(parameters["Client"].gqlCommandId) : "")
	}

	function init(){
		GqlTestTransport.reset()
		testCase.registeredQueries = []
		Events.subscribeEvent("RegisterSubscription", testCase.onRegisterSubscription)
	}

	function cleanup(){
		Events.unSubscribeEvent("RegisterSubscription", testCase.onRegisterSubscription)
	}

	// The changes of a list are followed once the list is read: a user who may not see the roles or the groups, e.g. the
	// creator of an organization in the personal space, asks for no subscription the server refuses
	function test_theListsAreFollowedOnceRead_data(){
		return [
			{tag: "roles", provider: "roleListDataProvider", commandId: "OnRolesCollectionChanged"},
			{tag: "groups", provider: "groupListDataProvider", commandId: "OnGroupsCollectionChanged"},
			{tag: "invitable users", provider: "invitableUsersListDataProvider", commandId: "OnUsersForInvitationCollectionChanged"}
		]
	}

	function test_theListsAreFollowedOnceRead(data){
		let client = createTemporaryObject(clientComp, testCase)
		wait(50)
		compare(testCase.registeredQueries.indexOf(data.commandId), -1, "Nothing is followed before the list is read")

		client[data.provider].fetch("")
		tryVerify(function(){ return testCase.registeredQueries.indexOf(data.commandId) >= 0 }, 5000, "The read list is followed")
	}

	function membershipResponse(membershipId, userId){
		return JSON.stringify({"data": {"FindMembership": {"membership": {"id": membershipId, "userId": userId, "tenantId": "tenant"}}}})
	}

	// Several members excluded at once are removed one after another, each reported under its own user.
	function test_excludedMembersAreRemovedOneByOne(){
		let client = createTemporaryObject(clientComp, testCase)
		let removedSpy = createTemporaryObject(spyComp, testCase, {"target": client, "signalName": "memberRemoved"})
		GqlTestTransport.queueResponse("FindMembership", membershipResponse("membership-1", "user-1"))
		GqlTestTransport.queueResponse("FindMembership", membershipResponse("membership-2", "user-2"))
		GqlTestTransport.queueResponse("RemoveMembership", JSON.stringify({"data": {"RemoveMembership": {"success": true}}}))
		GqlTestTransport.queueResponse("RemoveMembership", JSON.stringify({"data": {"RemoveMembership": {"success": true}}}))

		client.removeMember("tenant", "user-1")
		client.removeMember("tenant", "user-2")

		tryCompare(removedSpy, "count", 2, 5000)
		compare(removedSpy.signalArguments[0][0], "user-1")
		compare(removedSpy.signalArguments[1][0], "user-2")

		let commands = GqlTestTransport.requestedCommands().filter(function(command){
			return command === "FindMembership" || command === "RemoveMembership"
		})
		compare(commands, ["FindMembership", "RemoveMembership", "FindMembership", "RemoveMembership"])
	}

	// A late answer about one member does not pass for the permissions of the member asked after it
	function test_aLatePermissionAnswerIsDropped(){
		let client = createTemporaryObject(clientComp, testCase)
		let receivedSpy = createTemporaryObject(spyComp, testCase, {"target": client, "signalName": "organizationPermissionsReceived"})
		GqlTestTransport.queueDelay("GetOrganizationPermissions", 300)
		GqlTestTransport.queueResponse("GetOrganizationPermissions", JSON.stringify({"data": {"GetOrganizationPermissions": {"groups": [], "memberPermissions": ["/All"]}}}))
		GqlTestTransport.queueResponse("GetOrganizationPermissions", JSON.stringify({"data": {"GetOrganizationPermissions": {"groups": [], "memberPermissions": ["/One"]}}}))

		client.fetchOrganizationPermissions("tenant", "admin")
		client.fetchOrganizationPermissions("tenant", "plain")
		tryCompare(receivedSpy, "count", 1, 5000)
		wait(400)
		compare(receivedSpy.count, 1, "The late answer is dropped")
		compare(client.memberOrganizationPermissionsUserId, "plain")
		compare(client.memberOrganizationPermissionsTenantId, "tenant")
		compare(client.memberOrganizationPermissions, ["/One"])
	}

	// The permissions go to the membership of their member only
	function test_permissionsAreNotSavedToAnotherMembership(){
		let client = createTemporaryObject(clientComp, testCase)
		let failedSpy = createTemporaryObject(spyComp, testCase, {"target": client, "signalName": "requestFailed"})
		GqlTestTransport.queueResponse("FindMembership", membershipResponse("membership-1", "user-1"))
		client.setMemberOrganizationPermissionsByUser("tenant", "user-2", ["/All"])
		tryCompare(failedSpy, "count", 1, 5000)
		compare(GqlTestTransport.requestedCommands().indexOf("UpdateMembershipPermissions"), -1)
	}

	// A failed removal does not stop the members queued after it.
	function test_failedRemovalContinuesWithTheNextMember(){
		let client = createTemporaryObject(clientComp, testCase)
		let removedSpy = createTemporaryObject(spyComp, testCase, {"target": client, "signalName": "memberRemoved"})
		GqlTestTransport.queueResponse("FindMembership", JSON.stringify({"data": {"FindMembership": {"errorMessage": "Membership not found"}}}))
		GqlTestTransport.queueResponse("FindMembership", membershipResponse("membership-2", "user-2"))
		GqlTestTransport.queueResponse("RemoveMembership", JSON.stringify({"data": {"RemoveMembership": {"success": true}}}))

		client.removeMember("tenant", "user-1")
		client.removeMember("tenant", "user-2")

		tryCompare(removedSpy, "count", 1, 5000)
		compare(removedSpy.signalArguments[0][0], "user-2")
	}

	// A portion of the members sends every condition, so an optional number left out never goes as 0
	function test_organizationMemberPageSendsEveryCondition(){
		let client = createTemporaryObject(clientComp, testCase)
		GqlTestTransport.responseBody = JSON.stringify({"data": {"GetOrganizationMembers": {"rows": [
			{"kind": "Invitation", "userId": "u2", "userName": "Bea", "invitationId": "i1", "invitedByUserId": "u1", "invitedByName": "Ann"},
			{"kind": "Member", "userId": "u1", "userName": "Ann", "organizationPermissions": ["/A"]}], "totalCount": 31}}})

		let answer = null
		client.fetchOrganizationMemberPage("tenant", {"text": "a", "membersOnly": true, "userIds": ["u1", "u2"], "offset": 50, "count": 50}, function(data, errorText){
			answer = {"data": data, "errorText": errorText}
		})
		tryVerify(function(){ return answer !== null }, 5000)
		let request = GqlTestTransport.parseLastRequest()
		verify(request.parsed, "server-side parser rejected: " + GqlTestTransport.lastRequestBody)
		compare(request.commandId, "GetOrganizationMembers")
		compare(request.params.input.tenantId, "tenant")
		compare(request.params.input.text, "a")
		compare(request.params.input.membersOnly, true)
		compare(request.params.input.userIds, ["u1", "u2"])
		compare(request.params.input.offset, 50)
		compare(request.params.input.count, 50)
		compare(answer.errorText, "")
		compare(answer.data.totalCount, 31)
		compare(answer.data.rows.length, 2)
		compare(answer.data.rows[0].invitationId, "i1")
		compare(answer.data.rows[1].organizationPermissions, ["/A"])

		// The count only, and a request without a count asks for one
		let done = 0
		client.fetchOrganizationMemberPage("tenant", {"count": 0}, function(data, errorText){ done++ })
		tryVerify(function(){ return done === 1 }, 5000)
		compare(GqlTestTransport.parseLastRequest().params.input.count, 0)
		compare(GqlTestTransport.parseLastRequest().params.input.membersOnly, false)
		compare(GqlTestTransport.parseLastRequest().params.input.userIds, [])
		client.fetchOrganizationMemberPage("tenant", {}, function(data, errorText){ done++ })
		tryVerify(function(){ return done === 2 }, 5000)
		compare(GqlTestTransport.parseLastRequest().params.input.count, 1)
		compare(GqlTestTransport.parseLastRequest().params.input.offset, 0)
	}

	// A refusal of the server and a failed request reach the callback as an error
	function test_organizationMemberPageFailures(){
		let client = createTemporaryObject(clientComp, testCase)
		GqlTestTransport.responseBody = JSON.stringify({"data": {"GetOrganizationMembers": {"errorMessage": "Access denied"}}})

		let failure = ""
		client.fetchOrganizationMemberPage("tenant", {"count": 20}, function(data, errorText){
			failure = data === null ? errorText : "answered"
		})
		tryVerify(function(){ return failure !== "" }, 5000)
		compare(failure, "Access denied")

		GqlTestTransport.responseStatus = 500
		failure = ""
		client.fetchOrganizationMemberPage("tenant", {"count": 20}, function(data, errorText){
			failure = data === null ? (errorText || "failed") : "answered"
		})
		tryVerify(function(){ return failure !== "" }, 5000)
		verify(failure !== "answered")
	}

	// Each request answers its own callback, whichever comes first
	function test_organizationMemberAnswersReachTheirRequests(){
		let client = createTemporaryObject(clientComp, testCase)
		GqlTestTransport.queueResponse("GetOrganizationMembers", JSON.stringify({"data": {"GetOrganizationMembers": {"rows": [], "totalCount": 1}}}))
		GqlTestTransport.queueResponse("GetOrganizationMembers", JSON.stringify({"data": {"GetOrganizationMembers": {"rows": [], "totalCount": 2}}}))

		let totals = {}
		client.fetchOrganizationMemberPage("tenant", {"text": "first", "count": 20}, function(data, errorText){ totals.first = data.totalCount })
		client.fetchOrganizationMemberPage("tenant", {"text": "second", "count": 20}, function(data, errorText){ totals.second = data.totalCount })

		tryVerify(function(){ return totals.first !== undefined && totals.second !== undefined }, 5000)
		compare(totals.first, 1)
		compare(totals.second, 2)
	}

	// A portion of the address book sends every condition, so an optional number left out never goes as 0
	function test_addressBookPageSendsEveryCondition(){
		let client = createTemporaryObject(clientComp, testCase)
		GqlTestTransport.responseBody = JSON.stringify({"data": {"GetAddressBook": {"entries": [
			{"id": "request:r1", "kind": "IncomingRequest", "requestId": "r1", "partnerId": "t2", "partnerName": "Beta", "message": "Hi", "since": "2026-01-01T12:00:00.000Z"},
			{"id": "connection:c1", "kind": "Partner", "connectionId": "c1", "partnerId": "t3", "partnerName": "Gamma"}],
			"totalCount": 12, "incomingRequestCount": 3}}})

		let answer = null
		client.fetchAddressBookPage("tenant", {"text": "a", "partnerIds": ["t2", "t3"], "offset": 50, "count": 50}, function(data, errorText){
			answer = {"data": data, "errorText": errorText}
		})
		tryVerify(function(){ return answer !== null }, 5000)
		let request = GqlTestTransport.parseLastRequest()
		verify(request.parsed, "server-side parser rejected: " + GqlTestTransport.lastRequestBody)
		compare(request.commandId, "GetAddressBook")
		compare(request.params.input.tenantId, "tenant")
		compare(request.params.input.text, "a")
		compare(request.params.input.partnerIds, ["t2", "t3"])
		compare(request.params.input.offset, 50)
		compare(request.params.input.count, 50)
		compare(answer.errorText, "")
		compare(answer.data.totalCount, 12)
		compare(answer.data.incomingRequestCount, 3)
		compare(answer.data.entries.length, 2)
		compare(answer.data.entries[0].kind, "IncomingRequest")
		compare(answer.data.entries[0].requestId, "r1")
		compare(answer.data.entries[1].connectionId, "c1")

		// The counts only, and a request without a count asks for one
		let done = 0
		client.fetchAddressBookPage("tenant", {"count": 0}, function(data, errorText){ done++ })
		tryVerify(function(){ return done === 1 }, 5000)
		compare(GqlTestTransport.parseLastRequest().params.input.count, 0)
		compare(GqlTestTransport.parseLastRequest().params.input.text, "")
		compare(GqlTestTransport.parseLastRequest().params.input.partnerIds, [])
		client.fetchAddressBookPage("tenant", {}, function(data, errorText){ done++ })
		tryVerify(function(){ return done === 2 }, 5000)
		compare(GqlTestTransport.parseLastRequest().params.input.count, 1)
		compare(GqlTestTransport.parseLastRequest().params.input.offset, 0)
	}

	// A refusal of the server reaches the callback as an error; each request answers its own callback
	function test_addressBookFailuresAndAnswers(){
		let client = createTemporaryObject(clientComp, testCase)
		GqlTestTransport.queueResponse("GetAddressBook", JSON.stringify({"data": {"GetAddressBook": {"errorMessage": "Access denied"}}}))
		GqlTestTransport.queueResponse("GetAddressBook", JSON.stringify({"data": {"GetAddressBook": {"entries": [], "totalCount": 2, "incomingRequestCount": 1}}}))

		let results = {}
		client.fetchAddressBookPage("tenant", {"count": 20}, function(data, errorText){ results.first = data === null ? errorText : "answered" })
		client.fetchAddressBookPage("tenant", {"count": 20}, function(data, errorText){ results.second = data })

		tryVerify(function(){ return results.first !== undefined && results.second !== undefined }, 5000)
		compare(results.first, "Access denied")
		compare(results.second.totalCount, 2)
		compare(results.second.incomingRequestCount, 1)
	}

	// The permissions of a partner the organization set up: read and replaced, each answer to its own callback
	function test_thePermissionsOfAPartner(){
		let client = createTemporaryObject(clientComp, testCase)
		GqlTestTransport.queueResponse("GetPartnerTenant", JSON.stringify({"data": {"GetPartnerTenant": {"tenant":
			{"id": "p1", "name": "Beta", "tenantPermissions": ["/A/View"], "availablePermissions": ["/A/View", "/A/Edit"]}}}}))
		GqlTestTransport.queueResponse("GetPartnerTenant", JSON.stringify({"data": {"GetPartnerTenant": {"errorMessage": "Organization not found"}}}))
		GqlTestTransport.queueResponse("SetPartnerTenantPermissions", JSON.stringify({"data": {"SetPartnerTenantPermissions": {"success": true}}}))
		GqlTestTransport.queueResponse("SetPartnerTenantPermissions", JSON.stringify({"data": {"SetPartnerTenantPermissions": {"success": false, "errorMessage": "Not available"}}}))

		let results = {}
		client.fetchPartnerTenant("p1", function(data, errorText){ results.read = data })
		client.fetchPartnerTenant("p2", function(data, errorText){ results.refusedRead = data === null ? errorText : "answered" })
		tryVerify(function(){ return results.read !== undefined && results.refusedRead !== undefined }, 5000)
		compare(results.read.tenantPermissions.length, 1)
		compare(results.read.availablePermissions[1], "/A/Edit")
		compare(results.refusedRead, "Organization not found")

		client.setPartnerTenantPermissions("p1", ["/A/Edit"], function(data, errorText){ results.saved = data !== null && errorText === "" })
		tryVerify(function(){ return results.saved !== undefined }, 5000)
		verify(results.saved)
		let request = GqlTestTransport.parseLastRequest()
		verify(request.parsed, "server-side parser rejected: " + GqlTestTransport.lastRequestBody)
		compare(request.commandId, "SetPartnerTenantPermissions")
		compare(request.params.input.tenantId, "p1")
		compare(request.params.input.tenantPermissions, ["/A/Edit"])

		// Taking everything sends the empty list: the server refuses a request without it
		client.setPartnerTenantPermissions("p1", [], function(data, errorText){ results.refused = data === null ? errorText : "answered" })
		tryVerify(function(){ return results.refused !== undefined }, 5000)
		compare(results.refused, "Not available")
		compare(GqlTestTransport.parseLastRequest().params.input.tenantPermissions, [])
	}

	function requestsOf(commandIds){
		return GqlTestTransport.requests().filter(function(request){ return commandIds.indexOf(request.commandId) >= 0 })
	}

	// Leaving finds the membership of the user in the organization and removes it; the callback hears once, at the end
	function test_leavingRemovesTheMembershipOfTheUser(){
		let client = createTemporaryObject(clientComp, testCase)
		let previousUserId = AuthorizationController.userTokenProvider.userId
		AuthorizationController.userTokenProvider.userId = "user-1"
		GqlTestTransport.queueResponse("FindMembership", membershipResponse("membership-1", "user-1"))
		GqlTestTransport.queueResponse("RemoveMembership", JSON.stringify({"data": {"RemoveMembership": {"success": true}}}))

		let answers = []
		client.leaveOrganization("tenant", function(errorText){ answers.push(errorText) })
		AuthorizationController.userTokenProvider.userId = previousUserId
		tryVerify(function(){ return answers.length > 0 }, 5000)
		wait(100)
		compare(answers, [""])

		let requests = requestsOf(["FindMembership", "RemoveMembership"])
		compare(requests.length, 2)
		let find = GqlTestTransport.parseRequest(requests[0].body)
		verify(find.parsed, "server-side parser rejected: " + requests[0].body)
		compare(find.commandId, "FindMembership")
		compare(find.params.input.userId, "user-1")
		compare(find.params.input.tenantId, "tenant")
		let removal = GqlTestTransport.parseRequest(requests[1].body)
		compare(removal.commandId, "RemoveMembership")
		compare(removal.params.input.membershipId, "membership-1")
	}

	// A refusal at either step, or no membership, reaches the callback as an error; nothing more is removed
	function test_leavingFailures(){
		let client = createTemporaryObject(clientComp, testCase)
		let answer = null
		GqlTestTransport.queueResponse("FindMembership", JSON.stringify({"data": {"FindMembership": {"errorMessage": "Access denied"}}}))
		client.leaveOrganization("tenant", function(errorText){ answer = errorText })
		tryVerify(function(){ return answer !== null }, 5000)
		compare(answer, "Access denied")

		answer = null
		GqlTestTransport.queueResponse("FindMembership", JSON.stringify({"data": {"FindMembership": {"membership": null}}}))
		client.leaveOrganization("tenant", function(errorText){ answer = errorText })
		tryVerify(function(){ return answer !== null }, 5000)
		verify(answer !== "", "No membership is no leave")

		answer = null
		GqlTestTransport.queueResponse("FindMembership", membershipResponse("membership-1", "user-1"))
		GqlTestTransport.queueResponse("RemoveMembership", JSON.stringify({"data": {"RemoveMembership": {"success": false, "errorMessage": "The owner cannot leave"}}}))
		client.leaveOrganization("tenant", function(errorText){ answer = errorText })
		tryVerify(function(){ return answer !== null }, 5000)
		compare(answer, "The owner cannot leave")
		compare(requestsOf(["RemoveMembership"]).length, 1)
	}

	// The organization is removed as an element of the collection of the organizations
	function test_removingTheOrganization(){
		let client = createTemporaryObject(clientComp, testCase)
		GqlTestTransport.queueResponse("RemoveElements", JSON.stringify({"data": {"RemoveElements": {"success": true}}}))
		let answer = null
		client.removeOrganization("tenant", function(errorText){ answer = errorText })
		tryVerify(function(){ return answer !== null }, 5000)
		compare(answer, "")
		let request = GqlTestTransport.parseRequest(requestsOf(["RemoveElements"])[0].body)
		verify(request.parsed, "server-side parser rejected")
		compare(request.params.input.collectionId, "Tenants")
		compare(request.params.input.elementIds, ["tenant"])

		answer = null
		GqlTestTransport.queueResponse("RemoveElements", JSON.stringify({"data": {"RemoveElements": {"success": false}}}))
		client.removeOrganization("tenant", function(errorText){ answer = errorText })
		tryVerify(function(){ return answer !== null }, 5000)
		verify(answer !== "", "A refused removal is an error")

		answer = null
		GqlTestTransport.responseStatus = 500
		client.removeOrganization("tenant", function(errorText){ answer = errorText })
		tryVerify(function(){ return answer !== null }, 5000)
		verify(answer !== "", "A failed request is an error")
	}
}
