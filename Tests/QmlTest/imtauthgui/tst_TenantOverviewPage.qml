import QtQuick 2.12
import QtTest 1.12
import Acf 1.0
import imtcontrols 1.0
import imtauthgui 1.0

/**
	The overview of an organization lists what waits for its answer, one row a kind, and leads to the section that answers it.
*/
TestCase {
	id: testCase

	name: "TenantOverviewPage"
	when: windowShown

	Component {
		id: pageComp

		TenantOverviewPage {
			width: 900
			height: 600
		}
	}

	Component {
		id: spyComp

		SignalSpy {
			signalName: "openPageRequested"
		}
	}

	// Keeps the reads of the address book and the answers
	Component {
		id: tenantClientComp

		TenantManagementApiClient {
			property var reads: []
			property var commands: []

			function fetchAddressBookPage(tenantId, request, callback) {
				reads.push({tenant: tenantId, request: request, respond: callback})
			}
			function approveConnectionRequest(requestId, tenantId) { commands.push("approve " + requestId + " " + tenantId) }
			function rejectConnectionRequest(requestId, tenantId) { commands.push("reject " + requestId + " " + tenantId) }
		}
	}

	Component {
		id: connectionsClientComp

		UserConnectionsApiClient {
			property var reads: []
			property var answers: []

			function fetchUserConnectionRequests(tenantId, request, callback) {
				reads.push({tenant: tenantId, request: request, respond: callback})
			}
			function answerUserConnectionRequest(tenantId, requestId, isApproved, callback) {
				answers.push({tenant: tenantId, requestId: requestId, isApproved: isApproved, respond: callback})
			}
		}
	}

	Component {
		id: proposalsClientComp

		ContractProposalsApiClient {
			property var reads: []

			function fetchOrganizationProposals(tenantId, request, callback) {
				reads.push({tenant: tenantId, request: request, respond: callback})
			}
		}
	}

	// The buttons of the rows get their size from the decorator, which the test application has no style for
	Component {
		id: buttonDecoratorComp
		ButtonDecorator {}
	}

	property var previousButtonDecorator: null

	function initTestCase(){
		previousButtonDecorator = Style.buttonDecorator
		Style.buttonDecorator = buttonDecoratorComp
	}

	function cleanupTestCase(){
		Style.buttonDecorator = previousButtonDecorator
	}

	function init(){
		failOnWarning(/ReferenceError|TypeError/)
	}

	// The buttons are clicked where they are drawn: wait until the rows are laid out
	function click(button){
		verify(button !== null)
		tryVerify(function(){ return button.width > 0 && button.height > 0 }, 3000, "The button is laid out")
		waitForRendering(button)
		mouseClick(button)
	}

	function createPage(properties){
		// TestCase itself is invisible, the page needs a visible parent
		let page = createTemporaryObject(pageComp, testCase.parent, properties)
		verify(page !== null)
		return page
	}

	function rowTitle(page, objectName){
		let row = findChild(page, objectName)
		return findChild(row, "OverviewRowTitle").text
	}

	function test_onlyWhatWaitsIsListed(){
		let page = createPage({"shownPageIds": ["AddressBook", "UserConnections", "ContractProposals"],
							   "partnerRequestCount": 2, "userRequestCount": 0, "proposalCount": 1})
		verify(findChild(page, "OverviewPartnerRequests").visible)
		verify(!findChild(page, "OverviewUserRequests").visible)
		verify(findChild(page, "OverviewProposals").visible)
		verify(!findChild(page, "OverviewEmptyText").visible)
		compare(page.waitingCount, 3)
		compare(findChild(page, "OverviewWaitingHeader").text, "Waiting for your answer (3)")
		compare(rowTitle(page, "OverviewPartnerRequests"), "2 organization(s) ask to join the address book")
	}

	function test_aRowLeadsToItsSection(){
		let page = createPage({"shownPageIds": ["AddressBook"], "partnerRequestCount": 1})
		let spy = createTemporaryObject(spyComp, testCase, {"target": page})
		let button = findChild(findChild(page, "OverviewPartnerRequests"), "OverviewOpenButton")
		click(button)
		compare(spy.count, 1)
		compare(spy.signalArguments[0][0], "AddressBook")
	}

	function test_theEmptyListSaysWhy_data(){
		return [
			{"tag": "loading", "count": -1, "text": "Loading…"},
			{"tag": "failed", "count": -2, "text": "The requests could not be read. Open the sections to see them."},
			{"tag": "nothing", "count": 0, "text": "Nothing waits for the answer of the organization."}
		]
	}

	function test_theEmptyListSaysWhy(data){
		let page = createPage({"shownPageIds": ["AddressBook"], "partnerRequestCount": data.count})
		let emptyText = findChild(page, "OverviewEmptyText")
		verify(emptyText.visible)
		compare(emptyText.text, data.text)
	}

	// A section the editor does not show, for the lack of a permission, is neither counted as loading nor offered
	function test_aHiddenSectionIsNotOffered(){
		let page = createPage({"shownPageIds": ["Contracts"], "canAddPartner": true, "canCreateContract": true})
		verify(!page.isLoading)
		verify(!findChild(page, "OverviewMembersButton").visible)
		verify(!findChild(page, "OverviewAddPartnerButton").visible)
		verify(findChild(page, "OverviewNewContractButton").visible)

		let spy = createTemporaryObject(spyComp, testCase, {"target": page, "signalName": "pageActionRequested"})
		click(findChild(page, "OverviewNewContractButton"))
		compare(spy.count, 1)
		compare(spy.signalArguments[0][0], "Contracts")
		compare(spy.signalArguments[0][1], "openCreate")

		page.canCreateContract = false
		verify(!findChild(page, "OverviewNewContractButton").visible, "Without the right no new contract is offered")
	}

	// The right to a section is lost while the page is shown: what was counted for it goes with it
	function test_aSectionLostTakesItsCount(){
		let page = createPage({"shownPageIds": ["AddressBook", "UserConnections", "ContractProposals"],
							   "partnerRequestCount": 2, "userRequestCount": 3, "proposalCount": 4})
		compare(page.waitingCount, 9)
		page.shownPageIds = ["UserConnections", "ContractProposals"]
		compare(page.waitingCount, 7)
		verify(!findChild(page, "OverviewPartnerRequests").visible, "No row leads to a section that is not shown")
		page.shownPageIds = []
		compare(page.waitingCount, 0)
		verify(findChild(page, "OverviewEmptyText").visible)
	}

	// Another administrator answered A and B came: the count is the same, the rows are not
	function test_theRowsAreReadAgainForTheSameCount(){
		let client = createTemporaryObject(tenantClientComp, testCase)
		let connections = createTemporaryObject(connectionsClientComp, testCase)
		let proposals = createTemporaryObject(proposalsClientComp, testCase)
		let page = createPage({"tenantId": "org", "apiClient": client, "connectionsApiClient": connections, "proposalsApiClient": proposals,
							   "shownPageIds": ["AddressBook", "UserConnections", "ContractProposals"],
							   "partnerRequestCount": 1, "userRequestCount": 1, "proposalCount": 1})
		tryVerify(function(){ return client.reads.length === 1 && connections.reads.length === 1 && proposals.reads.length === 1 })
		client.reads[0].respond({entries: [{id: "request:a", kind: "IncomingRequest", requestId: "a", partnerName: "Alpha"}],
			totalCount: 1, incomingRequestCount: 1}, "")
		tryVerify(function(){ return findChild(page, "OverviewPartnerRequest_a") !== null })

		page.refreshPartnerRequests()
		page.refreshPartnerRequests()
		page.refreshUserRequests()
		page.refreshProposals()
		tryVerify(function(){ return client.reads.length > 1 && connections.reads.length > 1 && proposals.reads.length > 1 })
		wait(50)
		compare(client.reads.length, 2, "Asked twice at once, the rows are read once")
		client.reads[1].respond({entries: [{id: "request:b", kind: "IncomingRequest", requestId: "b", partnerName: "Beta"}],
			totalCount: 1, incomingRequestCount: 1}, "")
		tryVerify(function(){ return findChild(page, "OverviewPartnerRequest_b") !== null })
		compare(page.partnerRequests.length, 1)
		compare(page.waitingCount, 1 + 1 + 1)
	}

	// The requests to join the address book are answered in their rows; the rest of them is one row to the address book
	function test_aPartnerRequestIsAnsweredInItsRow(){
		let client = createTemporaryObject(tenantClientComp, testCase)
		let page = createPage({"tenantId": "org", "apiClient": client, "canAnswerPartners": true,
							   "shownPageIds": ["AddressBook"], "partnerRequestCount": 7})
		tryVerify(function(){ return client.reads.length > 0 })
		compare(client.reads.length, 1, "Made with all its properties, the page reads once")
		let read = client.reads[0]
		compare(read.tenant, "org")
		compare(read.request.count, 5, "The first rows only")
		read.respond({entries: [
			{id: "request:a", kind: "IncomingRequest", requestId: "a", partnerId: "pa", partnerName: "Alpha", message: "Let us work"},
			{id: "request:b", kind: "IncomingRequest", requestId: "b", partnerId: "pb", partnerName: "Beta"},
			{id: "request:out", kind: "OutgoingRequest", requestId: "out", partnerId: "pc", partnerName: "Gamma"}
		], totalCount: 9, incomingRequestCount: 7}, "")

		let alpha = null
		tryVerify(function(){
			alpha = findChild(page, "OverviewPartnerRequest_a")
			return alpha !== null
		})
		compare(findChild(alpha, "OverviewRowTitle").text, "\"Alpha\" asks to join the address book")
		verify(findChild(page, "OverviewPartnerRequest_out") === null, "A request sent by the organization waits for nobody here")
		compare(findChild(findChild(page, "OverviewPartnerRequests"), "OverviewRowTitle").text, "5 more organization(s) ask to join the address book")

		let spy = createTemporaryObject(spyComp, testCase, {"target": page, "signalName": "answered"})
		click(findChild(alpha, "OverviewPrimaryButton"))
		compare(client.commands, ["approve a org"])
		verify(!findChild(alpha, "OverviewPrimaryButton").enabled, "One answer at a time")
		client.connectionRequestApproved("c-a")
		compare(spy.count, 1, "The editor counts again")
		compare(page.busyId, "")
		compare(page.partnerRequests.length, 1, "The answered row goes at once")
		compare(page.partnerRequests[0].requestId, "b")
		compare(findChild(findChild(page, "OverviewPartnerRequests"), "OverviewRowTitle").text, "5 more organization(s) ask to join the address book",
				"The answered request is not counted among the rest")

		// A request that came meanwhile keeps the count of the badge: it is listed all the same
		tryVerify(function(){ return client.reads.length === 2 }, 3000, "The rows are read again")
		client.reads[1].respond({entries: [{id: "request:new", kind: "IncomingRequest", requestId: "new", partnerId: "pn", partnerName: "New"}],
			totalCount: 1, incomingRequestCount: 1}, "")
		tryVerify(function(){ return findChild(page, "OverviewPartnerRequest_new") !== null })
		verify(!findChild(page, "OverviewPartnerRequests").visible)
	}

	// Without the right to answer a request leads to its section
	function test_noAnswerWithoutTheRight(){
		let client = createTemporaryObject(tenantClientComp, testCase)
		let page = createPage({"tenantId": "org", "apiClient": client, "canAnswerPartners": false,
							   "shownPageIds": ["AddressBook"], "partnerRequestCount": 1})
		tryVerify(function(){ return client.reads.length > 0 })
		client.reads[client.reads.length - 1].respond({entries: [{id: "request:a", kind: "IncomingRequest", requestId: "a", partnerName: "Alpha"}],
			totalCount: 1, incomingRequestCount: 1}, "")
		let alpha = null
		tryVerify(function(){
			alpha = findChild(page, "OverviewPartnerRequest_a")
			return alpha !== null
		})
		verify(!findChild(alpha, "OverviewPrimaryButton").visible)
		page.answerPartner("a", true)
		compare(client.commands.length, 0)

		let spy = createTemporaryObject(spyComp, testCase, {"target": page})
		click(findChild(alpha, "OverviewOpenButton"))
		compare(spy.count, 1)
		compare(spy.signalArguments[0][0], "AddressBook")

		page.canAnswerPartners = true
		verify(!findChild(alpha, "OverviewOpenButton").visible, "With the right the row is answered in place")
		verify(findChild(alpha, "OverviewPrimaryButton").visible)
	}

	function test_aUserRequestLeadsToItsSectionWithoutTheRight(){
		let client = createTemporaryObject(connectionsClientComp, testCase)
		let page = createPage({"tenantId": "org", "connectionsApiClient": client, "canAnswerUsers": false,
							   "shownPageIds": ["UserConnections"], "userRequestCount": 1})
		tryVerify(function(){ return client.reads.length > 0 })
		client.reads[0].respond({"requests": [{"id": "r1", "userName": "anna@example.com"}], "totalCount": 1}, "")
		let row = null
		tryVerify(function(){
			row = findChild(page, "OverviewUserRequest_r1")
			return row !== null
		})
		verify(!findChild(row, "OverviewPrimaryButton").visible)
		let spy = createTemporaryObject(spyComp, testCase, {"target": page})
		click(findChild(row, "OverviewOpenButton"))
		compare(spy.count, 1)
		compare(spy.signalArguments[0][0], "UserConnections")
		compare(client.answers.length, 0)
	}

	function test_aUserRequestIsAnsweredInItsRow(){
		let client = createTemporaryObject(connectionsClientComp, testCase)
		let page = createPage({"tenantId": "org", "connectionsApiClient": client, "canAnswerUsers": true,
							   "shownPageIds": ["UserConnections"], "userRequestCount": 1})
		tryVerify(function(){ return client.reads.length > 0 })
		compare(client.reads[0].request, {"toAnswerOnly": true, "offset": 0, "count": 5})
		client.reads[0].respond({"requests": [{"id": "r1", "userName": "anna@example.com", "message": "Hello"}], "totalCount": 1}, "")
		let row = null
		tryVerify(function(){
			row = findChild(page, "OverviewUserRequest_r1")
			return row !== null
		})
		compare(findChild(row, "OverviewRowTitle").text, "anna@example.com asks to connect")

		let spy = createTemporaryObject(spyComp, testCase, {"target": page, "signalName": "answered"})
		click(findChild(row, "OverviewSecondaryButton"))
		compare(client.answers.length, 1)
		compare(client.answers[0].requestId, "r1")
		verify(!client.answers[0].isApproved)
		client.answers[0].respond({}, "")
		compare(spy.count, 1)
		compare(page.userRequests.length, 0, "The answered row goes at once")
		verify(!findChild(page, "OverviewUserRequests").visible, "The answered request is not offered again before the editor has counted")
		compare(page.waitingCount, 0)
		tryVerify(function(){ return client.reads.length === 2 }, 3000, "The rows are read again")
	}

	function test_aProposalOpensForTheReview(){
		let client = createTemporaryObject(proposalsClientComp, testCase)
		let page = createPage({"tenantId": "org", "proposalsApiClient": client,
							   "shownPageIds": ["ContractProposals"], "proposalCount": 1})
		tryVerify(function(){ return client.reads.length > 0 })
		compare(client.reads[0].request, {"pendingOnly": true, "offset": 0, "count": 5})
		client.reads[0].respond({"proposals": [{"id": "p1", "name": "Home service", "userName": "Anna"}], "totalCount": 1}, "")
		let row = null
		tryVerify(function(){
			row = findChild(page, "OverviewProposal_p1")
			return row !== null
		})
		compare(findChild(row, "OverviewRowTitle").text, "\"Home service\" from Anna")
		verify(!findChild(page, "OverviewProposals").visible, "All proposals are listed: no row for the rest")
		let spy = createTemporaryObject(spyComp, testCase, {"target": page, "signalName": "openProposalRequested"})
		click(findChild(row, "OverviewOpenButton"))
		compare(spy.count, 1)
		compare(spy.signalArguments[0][0], "p1")
	}
}
