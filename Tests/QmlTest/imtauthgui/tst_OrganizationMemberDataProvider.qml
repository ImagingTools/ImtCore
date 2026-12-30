import QtQuick 2.12
import QtTest 1.12
import Acf 1.0
import imtcontrols 1.0
import imtcolgui 1.0
import imtauthgui 1.0

TestCase {
	id: testCase

	name: "OrganizationMemberDataProvider"
	when: windowShown

	// The members as the server gives them, a portion at a time; the answers wait for the test when it says so
	Component {
		id: apiClientComp

		QtObject {
			property var people: []
			property var requests: []
			property var callbacks: []
			property bool answersAtOnce: true
			// As the server: the answer comes after the request
			property bool answersLater: false
			property string failure: ""

			signal organizationPermissionsReceived()
			signal memberPermissionsUpdated()
			signal requestFailed(string message)
			signal memberRemoved(string userId)
			signal invitationCreated()
			signal invitationRevoked(string invitationId)
			signal invitationResent(string invitationId)
			signal ownershipTransferred()

			property var userDocumentManager: null
			property var administratorOrganizationPermissions: []

			function fetchOrganizationMemberPage(tenantId, request, callback){
				requests.push({"tenantId": tenantId, "request": request})
				callbacks.push(callback)
				if (answersLater)
					Qt.callLater(answer)
				else if (answersAtOnce)
					answer()
			}

			function answer(){
				let index = requests.length - callbacks.length
				let request = requests[index].request
				let callback = callbacks.shift()
				if (failure !== ""){
					callback(null, failure)
					return
				}
				let rows = []
				for (let i = 0; i < people.length; ++i){
					let person = people[i]
					if (request.membersOnly && person.kind !== "Member")
						continue
					if (request.userIds.length > 0 && request.userIds.indexOf(person.userId) < 0)
						continue
					if (request.text !== "" && person.userName.toLowerCase().indexOf(request.text.toLowerCase()) < 0)
						continue
					rows.push(person)
				}
				callback({"rows": rows.slice(request.offset, request.offset + request.count), "totalCount": rows.length}, "")
			}

			function fetchOrganizationPermissions(tenantId, userId){}
		}
	}

	Component {
		id: providerComp

		OrganizationMemberDataProvider {
		}
	}

	Component {
		id: stateManagerComp

		QtObject {
			property bool canViewOrganizationPermissions: true
			property bool canEditOrganizationMemberPermissions: false
			property bool canInviteOrganizationMember: true
			property bool canExcludeOrganizationMember: true
			property bool canChangeOrganizationMember: false
			property bool isOwner: true

			function hasAnyPermission(ids){ return false }
			function hasPermission(id){ return false }
			function isInvitationExpired(expiresAt){ return false }
			function formatInvitationInfo(invitedByName, expiresAt){ return "by " + invitedByName }
		}
	}

	Component {
		id: pageComp

		TenantMembersPage {
			width: 800
			height: 600
		}
	}

	function people(count){
		let retVal = [{"kind": "Invitation", "userId": "u0", "userName": "Ann", "invitationId": "i0", "invitedByUserId": "owner",
			"invitedByName": "Olga", "createdAt": "2026-01-02T10:00:00.000", "expiresAt": "2026-01-09T10:00:00.000"}]
		for (let i = 1; i < count; ++i){
			retVal.push({"kind": "Member", "userId": "u" + i, "userName": "Member " + i, "organizationPermissions": i === 1 ? ["/A", "/B"] : []})
		}
		return retVal
	}

	function createProvider(count, properties){
		let apiClient = createTemporaryObject(apiClientComp, testCase, {"people": people(count)})
		let values = {"apiClient": apiClient, "tenantId": "tenant"}
		for (let key in properties)
			values[key] = properties[key]
		let provider = createTemporaryObject(providerComp, testCase, values)
		return {"apiClient": apiClient, "provider": provider}
	}

	// A portion asks for the page size with the text of the search, and the rows tell invitations from members
	function test_aPortionOfThePeople(){
		let context = createProvider(120)
		context.provider.fetch("")

		compare(context.apiClient.requests.length, 1)
		let request = context.apiClient.requests[0]
		compare(request.tenantId, "tenant")
		compare(request.request.text, "")
		compare(request.request.membersOnly, false)
		compare(request.request.userIds, [])
		compare(request.request.offset, 0)
		compare(request.request.count, 50)

		compare(context.provider.items.length, 50)
		compare(context.provider.totalCount, 120)
		verify(context.provider.hasMore)

		let invitation = context.provider.items[0]
		compare(invitation.id, "inv_i0")
		compare(invitation.kind, "invitation")
		compare(invitation.title, "Ann")
		compare(invitation.userId, "u0")
		compare(invitation.sourceData.id, "i0")
		compare(invitation.sourceData.userId, "u0")
		compare(invitation.sourceData.userName, "Ann")
		compare(invitation.sourceData.invitedByName, "Olga")
		compare(invitation.sourceData.expiresAt, "2026-01-09T10:00:00.000")
		compare(invitation.sourceData.status, "Pending")

		let member = context.provider.items[1]
		compare(member.id, "u1")
		compare(member.kind, "member")
		compare(member.name, "Member 1")
		compare(member.sourceData.id, "u1")
		compare(member.sourceData.organizationPermissions, ["/A", "/B"])

		context.provider.fetchMore()
		compare(context.apiClient.requests[1].request.offset, 50)
		compare(context.provider.items.length, 100)
		context.provider.fetchMore()
		compare(context.provider.items.length, 120)
		verify(!context.provider.hasMore, "The last portion")

		context.provider.fetch("member 11")
		compare(context.apiClient.requests[3].request.text, "member 11")
		compare(context.apiClient.requests[3].request.offset, 0)
		compare(context.provider.totalCount, 11)
	}

	// Only the members, as for the choice of a responsible person
	function test_onlyTheMembers(){
		let context = createProvider(5, {"membersOnly": true})
		context.provider.fetch("")

		compare(context.apiClient.requests[0].request.membersOnly, true)
		compare(context.provider.items.length, 4)
		compare(context.provider.items[0].id, "u1")
	}

	// The external users the organization created come as rows of their own kind
	function test_externalUsers(){
		let context = createProvider(3)
		context.apiClient.people = context.apiClient.people.concat([{"kind": "External", "userId": "x1", "userName": "Kira"}])
		context.provider.fetch("")

		compare(context.provider.items.length, 4)
		let external = context.provider.items[3]
		compare(external.id, "x1")
		compare(external.kind, "external")
		compare(external.title, "Kira")
		compare(external.sourceData.id, "x1")
		compare(external.sourceData.organizationPermissions, [])
	}

	// A refusal of the server is the error of the list
	function test_aRefusalIsTheErrorOfTheList(){
		let context = createProvider(5)
		context.apiClient.failure = "Access denied"
		context.provider.fetch("")

		verify(context.provider.error !== null)
		compare(context.provider.error.message, "Access denied")
		compare(context.provider.items.length, 0)
	}

	// The names of chosen people are read by their user IDs; an invitation is no user to read
	function test_chosenPeopleAreReadByTheirIds(){
		let context = createProvider(5)
		context.provider.setPreselectedIds(["u2", "inv_i0", "u3"])
		tryVerify(function(){ return context.apiClient.requests.length > 0 }, 3000)

		let request = context.apiClient.requests[context.apiClient.requests.length - 1].request
		compare(request.userIds, ["u2", "u3"])
		compare(request.count, 2)
		compare(request.offset, 0)
		compare(context.provider.getSelectedItemText("u3"), "Member 3")
	}

	// Another organization reads the list again, an organization before any read does not
	function test_anotherOrganizationIsReadAgain(){
		let context = createProvider(5)
		context.provider.tenantId = "other"
		compare(context.apiClient.requests.length, 0, "Nothing is read before the list is asked")

		context.provider.fetch("ann")
		context.provider.tenantId = "third"
		compare(context.apiClient.requests.length, 2)
		compare(context.apiClient.requests[1].tenantId, "third")
		compare(context.apiClient.requests[1].request.text, "ann", "The search stays")
	}

	// An outdated answer is dropped: the count of the newest search stays
	function test_anOutdatedAnswerIsDropped(){
		let context = createProvider(30)
		context.apiClient.answersAtOnce = false
		context.provider.fetch("")
		context.provider.fetch("member 2")
		compare(context.apiClient.requests.length, 2)

		context.apiClient.answer()
		compare(context.provider.totalCount, 0, "The first answer is outdated")
		context.apiClient.answer()
		compare(context.provider.totalCount, 11)
		compare(context.provider.items.length, 11)
	}

	function createPage(count){
		let apiClient = createTemporaryObject(apiClientComp, testCase, {"people": people(count), "answersLater": true})
		let page = createTemporaryObject(pageComp, testCase.parent, {"apiClient": apiClient,
			"stateManager": createTemporaryObject(stateManagerComp, testCase),
			"model": {"m_id": "tenant", "m_ownerId": "owner", "m_creatorId": "", "m_currentUserId": "owner"}})
		tryVerify(function(){ return page.effectiveModel.length > 0 }, 3000, "The first portion is shown")
		apiClient.answersLater = false
		return {"apiClient": apiClient, "page": page}
	}

	// The page shows the first portion, not the organization
	function test_thePageShowsAPortion(){
		let context = createPage(120)

		compare(context.page.effectiveModel.length, 50)
		let lastRequest = context.apiClient.requests[context.apiClient.requests.length - 1]
		compare(lastRequest.tenantId, "tenant")
		compare(lastRequest.request.count, 50)

		let invitation = context.page.__findItemById("inv_i0")
		verify(invitation !== null)
		let row = context.page.createRow(invitation)
		compare(row.kind, "invitation")
		compare(row.name, "Ann")
		compare(row.role, "Invited")
		compare(row.status, "Pending")
		compare(row.details, "by Olga")
		compare(context.page.createRow(context.page.__findItemById("u2")).role, "Member")
	}

	function test_aChangeReadsTheRowsAgain_data(){
		return [
			{"tag": "member removed", "signalName": "memberRemoved", "argument": "u2"},
			{"tag": "invitation created", "signalName": "invitationCreated"},
			{"tag": "invitation revoked", "signalName": "invitationRevoked", "argument": "i0"},
			{"tag": "invitation resent", "signalName": "invitationResent", "argument": "i0"},
			{"tag": "ownership transferred", "signalName": "ownershipTransferred"}
		]
	}

	// After a change the loaded rows are read again in one request, the rows stay meanwhile
	function test_aChangeReadsTheRowsAgain(data){
		let context = createPage(120)
		context.page.dataProvider.fetchMore()
		compare(context.page.dataProvider.items.length, 100)
		let readCount = context.apiClient.requests.length

		context.apiClient.people = people(119)
		context.apiClient.answersAtOnce = false
		if (data.argument !== undefined)
			context.apiClient[data.signalName](data.argument)
		else
			context.apiClient[data.signalName]()

		compare(context.apiClient.requests.length, readCount + 1)
		compare(context.apiClient.requests[readCount].request.offset, 0)
		compare(context.apiClient.requests[readCount].request.count, 100, "All loaded rows at once")
		compare(context.page.dataProvider.items.length, 100, "The rows stay until the answer")

		context.apiClient.answer()
		compare(context.page.dataProvider.totalCount, 119)
		compare(context.page.effectiveModel.length, 100, "The page shows the rows read again")
	}

	// The server tells of a change of the members of this organization, not of another one
	function test_aChangeReportedByTheServer(){
		let context = createPage(10)
		let readCount = context.apiClient.requests.length

		AuthorizationController.tenantMembersChanged("other")
		compare(context.apiClient.requests.length, readCount)

		AuthorizationController.tenantMembersChanged("tenant")
		compare(context.apiClient.requests.length, readCount + 1)
	}
}
