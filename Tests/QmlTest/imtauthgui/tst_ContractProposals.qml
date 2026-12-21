import QtQuick 2.12
import QtTest 1.12
import imtauthgui 1.0
import imtqmltest 1.0
import Acf 1.0
import imtcontrols 1.0

/**
	The contracts the users propose: one page for the proposals of the user in its personal space and for those an
	organization got with their answers, the proposal to a connected organization, and the requests the GraphQL client
	sends for them.
*/
TestCase {
	id: testCase

	name: "ContractProposals"
	when: windowShown

	// Records what the pages send; the answers are given by the test
	Component {
		id: proposalsClientComp

		QtObject {
			property var myReads: []
			property var organizationReads: []
			property var proposalReads: []
			property var commands: []

			function fetchMyProposals(request, callback){
				myReads.push({"request": request, "callback": callback})
			}
			function proposeContract(tenantId, name, terms, message, callback){
				commands.push({"name": "propose", "tenantId": tenantId, "contractName": name, "terms": terms, "message": message, "callback": callback})
			}
			function withdrawProposal(proposalId, callback){
				commands.push({"name": "withdraw", "proposalId": proposalId, "callback": callback})
			}
			function fetchProposal(proposalId, tenantId, callback){
				proposalReads.push({"proposalId": proposalId, "tenantId": tenantId, "callback": callback})
			}
			function fetchOrganizationProposals(tenantId, request, callback){
				organizationReads.push({"tenantId": tenantId, "request": request, "callback": callback})
			}
			function acceptProposal(tenantId, proposalId, callback){
				commands.push({"name": "accept", "tenantId": tenantId, "proposalId": proposalId, "callback": callback})
			}
			function declineProposal(tenantId, proposalId, reason, callback){
				commands.push({"name": "decline", "tenantId": tenantId, "proposalId": proposalId, "reason": reason, "callback": callback})
			}
		}
	}

	Component {
		id: connectionsClientComp

		QtObject {
			property var connectionReads: []
			property var requestReads: []

			function fetchMyConnections(request, callback){
				connectionReads.push({"request": request, "callback": callback})
			}
			function fetchMyConnectionRequests(request, callback){
				requestReads.push({"request": request, "callback": callback})
			}
		}
	}

	// The permissions of the member viewing the organization
	Component {
		id: stateManagerComp

		QtObject {
			property bool canEditContracts: true
		}
	}

	Component {
		id: myPageComp

		ContractProposalsPage {
			side: "User"
		}
	}

	Component {
		id: organizationPageComp

		ContractProposalsPage {
			side: "Organization"
		}
	}

	Component {
		id: connectionsPageComp

		UserConnectionsPage {
			side: "User"
		}
	}

	Component {
		id: dialogViewComp

		DialogManagerView {
			width: 1000
			height: 800
		}
	}

	Component {
		id: dialogDecoratorComp

		DialogDecorator {}
	}

	Component {
		id: buttonDecoratorComp

		ButtonDecorator {}
	}

	// The input of the reason draws its own text
	Component {
		id: textEditDecoratorComp

		Item {
			z: -1
		}
	}

	function init(){
		failOnWarning(/ReferenceError|TypeError/)
	}

	// The styles a dialog test replaced, given back when its dialogs are closed
	property var previousStyle: null

	function cleanup(){
		while (ModalDialogManager.count > 0)
			ModalDialogManager.closeDialog()
		if (testCase.previousStyle) {
			// The closed dialogs are destroyed later; their inputs must not lose their decorators before
			wait(50)
			Style.dialogDecorator = testCase.previousStyle.dialogDecorator
			Style.buttonDecorator = testCase.previousStyle.buttonDecorator
			Style.textEditDecorator = testCase.previousStyle.textEditDecorator
			testCase.previousStyle = null
		}
	}

	function proposal(id, status){
		return {"id": id, "tenantId": "t1", "tenantName": "Acme", "userId": "u1", "userName": "Kira", "name": "Contract " + id,
			"message": "Please " + id, "status": status, "contractId": status === "Accepted" ? "c" + id : "",
			"reason": status === "Declined" ? "Not now" : "", "createdAt": "2027-03-04T10:00:00Z"}
	}

	function createMyPage(client){
		let page = createTemporaryObject(myPageComp, testCase, {"apiClient": client, "width": 900, "height": 600})
		verify(page)
		return page
	}

	function createOrganizationPage(client, tenantId, canEdit){
		let stateManager = createTemporaryObject(stateManagerComp, testCase, {"canEditContracts": canEdit})
		let page = createTemporaryObject(organizationPageComp, testCase, {"apiClient": client, "tenantId": tenantId,
			"stateManager": stateManager, "width": 900, "height": 600})
		verify(page)
		return page
	}

	// --- The proposals of the user ---

	function test_theProposalsOfTheUserAreReadAPageAtATime(){
		let client = createTemporaryObject(proposalsClientComp, testCase)
		let page = testCase.createMyPage(client)
		page.updateGui()
		compare(client.myReads.length, 1)
		compare(client.myReads[0].request, {"text": "", "offset": 0, "count": 50})
		client.myReads[0].callback({"proposals": [testCase.proposal("p1", "Pending"), testCase.proposal("p2", "Accepted"),
			testCase.proposal("p3", "Declined"), testCase.proposal("p4", "Withdrawn")], "totalCount": 120}, "")
		compare(page.rows.length, 4)
		compare(page.rows[0].name, "Contract p1")
		compare(page.rows[0].organization, "Acme")
		compare(page.rows[0].state, "Waiting for the organization")
		compare(page.rows[0].since, "04.03.2027")
		compare(page.rows[0].isPending, true)
		compare(page.rows[1].state, "Accepted: the organization prepares the contract")
		compare(page.rows[1].isPending, false)
		compare(page.rows[2].state, "Declined")
		compare(page.rows[2].answer, "Not now")
		compare(page.rows[3].state, "Withdrawn")
		compare(page.__totalCount, 120)

		// The search starts from the first page; the same search reads nothing again
		page.__offset = 50
		page.setFilter("acme")
		compare(client.myReads[1].request, {"text": "acme", "offset": 0, "count": 50})
		client.myReads[1].callback({"proposals": [], "totalCount": 0}, "")
		page.setFilter("acme")
		compare(client.myReads.length, 2)
	}

	function test_aReadingOfTheUserWaitsAndAPagePastTheEndReadsTheLastOne(){
		let client = createTemporaryObject(proposalsClientComp, testCase)
		let page = testCase.createMyPage(client)
		page.__offset = 100
		page.updateGui()
		page.updateGui()
		compare(client.myReads.length, 1, "The second reading waits")
		client.myReads[0].callback({"proposals": [], "totalCount": 60}, "")
		compare(client.myReads.length, 2)
		compare(client.myReads[1].request.offset, 50, "The last page is read")
	}

	function test_anAnswerOfAnotherClientIsDroppedAndAFailedReadShowsNothing(){
		let client = createTemporaryObject(proposalsClientComp, testCase)
		let other = createTemporaryObject(proposalsClientComp, testCase)
		let page = testCase.createMyPage(client)
		page.updateGui()
		page.apiClient = other
		client.myReads[0].callback({"proposals": [testCase.proposal("p1", "Pending")], "totalCount": 1}, "")
		compare(page.rows.length, 0, "The proposals of the client before are not shown")

		page.updateGui()
		other.myReads[0].callback({"proposals": [testCase.proposal("p1", "Pending")], "totalCount": 1}, "")
		compare(page.rows.length, 1)
		page.updateGui()
		other.myReads[1].callback(null, "")
		compare(page.rows.length, 0)
		compare(page.__totalCount, 0)
	}

	function test_theUserWithdrawsOneAtATime(){
		let client = createTemporaryObject(proposalsClientComp, testCase)
		let page = testCase.createMyPage(client)
		page.withdraw("p1")
		page.withdraw("p2")
		compare(client.commands.length, 1, "Another command waits for the first")
		compare(client.commands[0].name, "withdraw")
		compare(client.commands[0].proposalId, "p1")
		verify(page.busy)
		client.commands[0].callback(null, "The proposal is not pending")
		verify(!page.busy, "A refusal frees the page")
		compare(client.myReads.length, 1, "The list is read again")
		page.withdraw("p2")
		client.commands[1].callback({"success": true}, "")
		compare(client.myReads.length, 1, "The reading waits for the one before")
	}

	// --- The proposal to a connected organization ---

	function test_aConnectedOrganizationIsOfferedAProposal(){
		let connections = createTemporaryObject(connectionsClientComp, testCase)
		let proposals = createTemporaryObject(proposalsClientComp, testCase)
		let page = createTemporaryObject(connectionsPageComp, testCase, {"apiClient": connections, "width": 900, "height": 600})
		verify(page)
		page.updateGui()
		connections.requestReads[0].callback({"requests": [], "totalCount": 0}, "")
		connections.connectionReads[0].callback({"connections": [{"tenantId": "t1", "tenantName": "Acme", "channel": "Code",
			"connectedAt": "2027-02-03T10:00:00Z", "isRemovable": true}], "totalCount": 1}, "")

		// Without a client of the proposals nothing is proposed
		page.openProposeDialog("t1")
		compare(ModalDialogManager.count, 0)
		page.proposeContract("t1", "Supply", "Terms", "")
		compare(proposals.commands.length, 0)

		page.proposalsApiClient = proposals
		page.openProposeDialog("unknown")
		compare(ModalDialogManager.count, 0)
		page.openProposeDialog("t1")
		compare(ModalDialogManager.count, 1)
		ModalDialogManager.closeDialog()

		// A name is needed; the name and the message are trimmed, the terms are sent as written
		page.proposeContract("t1", "   ", "Terms", "")
		compare(proposals.commands.length, 0)
		page.proposeContract("t1", "  Supply  ", " Deliver\nweekly ", "  Hi  ")
		compare(proposals.commands.length, 1)
		compare(proposals.commands[0].name, "propose")
		compare(proposals.commands[0].tenantId, "t1")
		compare(proposals.commands[0].contractName, "Supply")
		compare(proposals.commands[0].terms, " Deliver\nweekly ")
		compare(proposals.commands[0].message, "Hi")
		verify(page.busy)
		page.proposeContract("t1", "Rent", "", "")
		compare(proposals.commands.length, 1, "Another command waits for the first")
		proposals.commands[0].callback({"proposalId": "p9"}, "")
		verify(!page.busy)
	}

	function hasAncestor(item, typeName){
		for (let current = item ? item.parent : null; current; current = current.parent) {
			if (String(current).indexOf(typeName) === 0)
				return true
		}
		return false
	}

	// The terms are a field of the proposal like its name and its message, and they are sent as written
	function test_theTermsOfAProposalAreAFieldOfTheDialog(){
		let connections = createTemporaryObject(connectionsClientComp, testCase)
		let proposals = createTemporaryObject(proposalsClientComp, testCase)
		testCase.previousStyle = {"dialogDecorator": Style.dialogDecorator, "buttonDecorator": Style.buttonDecorator,
			"textEditDecorator": Style.textEditDecorator}
		Style.dialogDecorator = dialogDecoratorComp
		Style.buttonDecorator = buttonDecoratorComp
		Style.textEditDecorator = textEditDecoratorComp
		createTemporaryObject(dialogViewComp, testCase.parent)
		let page = createTemporaryObject(connectionsPageComp, testCase, {"apiClient": connections, "proposalsApiClient": proposals,
			"width": 900, "height": 600})
		page.updateGui()
		connections.requestReads[0].callback({"requests": [], "totalCount": 0}, "")
		connections.connectionReads[0].callback({"connections": [{"tenantId": "t1", "tenantName": "Acme", "channel": "Code",
			"connectedAt": "2027-02-03T10:00:00Z", "isRemovable": true}], "totalCount": 1}, "")

		page.openProposeDialog("t1")
		tryCompare(ModalDialogManager, "count", 1)
		let dialog = ModalDialogManager.topItem
		tryVerify(function(){ return dialog.contentItem && findChild(dialog.contentItem, "ProposeTerms") !== null }, 3000)
		let name = findChild(dialog.contentItem, "ProposeName")
		let terms = findChild(dialog.contentItem, "ProposeTerms")
		verify(testCase.hasAncestor(terms, "GroupElementView"), "The terms are in the group of the fields")
		verify(testCase.hasAncestor(name, "GroupElementView"))

		name.text = "Supply"
		terms.text = " Deliver\nweekly "
		compare(dialog.contentItem.terms, " Deliver\nweekly ")
		dialog.finished(Enums.ok)
		compare(proposals.commands.length, 1)
		compare(proposals.commands[0].contractName, "Supply")
		compare(proposals.commands[0].terms, " Deliver\nweekly ")
	}

	// --- The proposals of an organization ---

	function test_theProposalsOfTheOrganizationShown(){
		let client = createTemporaryObject(proposalsClientComp, testCase)
		let page = testCase.createOrganizationPage(client, "", true)
		page.updateGui()
		compare(client.organizationReads.length, 0, "Nothing is read without an organization")

		page.tenantId = "t1"
		page.updateGui()
		compare(client.organizationReads.length, 1)
		compare(client.organizationReads[0].tenantId, "t1")
		compare(client.organizationReads[0].request, {"text": "", "offset": 0, "count": 50})
		client.organizationReads[0].callback({"proposals": [testCase.proposal("p1", "Pending"), testCase.proposal("p2", "Declined")], "totalCount": 2}, "")
		compare(page.rows.length, 2)
		compare(page.rows[0].user, "Kira")
		compare(page.rows[0].message, "Please p1")
		compare(page.rows[0].isPending, true)
		compare(page.rows[1].isPending, false)

		// Another organization starts again; the answer for the one before is dropped
		page.updateGui()
		page.tenantId = "t2"
		client.organizationReads[1].callback({"proposals": [testCase.proposal("p1", "Pending")], "totalCount": 1}, "")
		compare(page.rows.length, 0)
		page.updateGui()
		compare(client.organizationReads[2].tenantId, "t2")
	}

	function test_theOrganizationAcceptsAndDeclinesOneAtATime(){
		let client = createTemporaryObject(proposalsClientComp, testCase)
		let page = testCase.createOrganizationPage(client, "t1", true)
		let created = []
		page.contractCreated.connect(function(contractId){ created.push(contractId) })

		page.accept("p1")
		page.decline("p2", "No")
		compare(client.commands.length, 1, "Another command waits for the first")
		compare(client.commands[0].name, "accept")
		compare(client.commands[0].tenantId, "t1")
		compare(client.commands[0].proposalId, "p1")
		client.commands[0].callback({"contractId": "c1"}, "")
		compare(created, ["c1"], "The draft is opened")
		verify(!page.busy)
		compare(client.organizationReads.length, 1, "The list is read again")
		client.organizationReads[0].callback({"proposals": [], "totalCount": 0}, "")

		// A refusal opens nothing
		page.accept("p3")
		client.commands[1].callback(null, "The proposal is not pending")
		compare(created, ["c1"])
		verify(!page.busy)

		page.decline("p2", "  Not now  ")
		compare(client.commands[2].name, "decline")
		compare(client.commands[2].reason, "Not now")
		client.commands[2].callback({"success": true}, "")
		verify(!page.busy)
	}

	function test_withoutThePermissionNothingIsAnswered(){
		let client = createTemporaryObject(proposalsClientComp, testCase)
		let page = testCase.createOrganizationPage(client, "t1", false)
		verify(!page.canAnswer)
		page.accept("p1")
		page.decline("p1", "")
		compare(client.commands.length, 0)

		// The proposal is still shown, with its terms read for the organization, but it cannot be answered
		let dialog = testCase.openProposalDialog(client, page)
		verify(!dialog.canAnswer)
		compare(testCase.buttonEnabled(dialog, Enums.yes), null)
	}

	// Whether the button of the dialog is enabled; null without the button
	function buttonEnabled(dialog, buttonId){
		for (let i = 0; i < dialog.buttonsModel.count; i++) {
			if (dialog.buttonsModel.get(i).id === buttonId)
				return dialog.buttonsModel.get(i).enabled
		}
		return null
	}

	// Opens the dialog of the pending proposal p1 and gives its terms
	function openProposalDialog(client, page){
		testCase.previousStyle = {"dialogDecorator": Style.dialogDecorator, "buttonDecorator": Style.buttonDecorator,
			"textEditDecorator": Style.textEditDecorator}
		Style.dialogDecorator = dialogDecoratorComp
		Style.buttonDecorator = buttonDecoratorComp
		Style.textEditDecorator = textEditDecoratorComp
		createTemporaryObject(dialogViewComp, testCase.parent)

		page.updateGui()
		client.organizationReads[client.organizationReads.length - 1].callback({"proposals": [testCase.proposal("p1", "Pending")], "totalCount": 1}, "")
		page.openProposal("unknown")
		compare(ModalDialogManager.count, 0)
		page.openProposal("p1")
		tryCompare(ModalDialogManager, "count", 1)
		tryVerify(function(){ return ModalDialogManager.topItem !== null && ModalDialogManager.topItem.proposal !== undefined }, 3000, "The proposal opens")
		let dialog = ModalDialogManager.topItem
		compare(client.proposalReads.length, 1, "The terms are read when the proposal opens")
		compare(client.proposalReads[0].proposalId, "p1")
		compare(client.proposalReads[0].tenantId, "t1")
		if (dialog.canAnswer) {
			compare(testCase.buttonEnabled(dialog, Enums.yes), false, "The answer waits for the terms")
			compare(testCase.buttonEnabled(dialog, Enums.no), false)
		}
		let full = testCase.proposal("p1", "Pending")
		full.terms = "Deliver weekly"
		client.proposalReads[0].callback({"proposal": full}, "")
		compare(dialog.proposal.terms, "Deliver weekly")

		return dialog
	}

	function test_aMemberWithThePermissionAnswersInTheDialog(){
		let client = createTemporaryObject(proposalsClientComp, testCase)
		let page = testCase.createOrganizationPage(client, "t1", true)
		let dialog = testCase.openProposalDialog(client, page)
		verify(dialog.canAnswer)
		compare(testCase.buttonEnabled(dialog, Enums.yes), true, "The terms shown, the proposal is accepted")
		compare(testCase.buttonEnabled(dialog, Enums.no), true, "The terms shown, the proposal is declined")
		dialog.finished(Enums.yes)
		compare(client.commands.length, 1)
		compare(client.commands[0].name, "accept")
		compare(client.commands[0].proposalId, "p1")
	}

	// --- The two sides of one page ---

	// The user withdraws its own proposals only, the organization answers the proposals it got only
	function test_eachSideSendsOnlyItsCommands(){
		let client = createTemporaryObject(proposalsClientComp, testCase)
		let myPage = testCase.createMyPage(client)
		myPage.accept("p1")
		myPage.decline("p1", "No")
		verify(!myPage.canAnswer, "The user answers no proposal")
		compare(client.commands.length, 0)
		myPage.openProposal("p1")
		compare(ModalDialogManager.count, 0, "The user opens no proposal to answer")

		let organizationPage = testCase.createOrganizationPage(client, "t1", true)
		organizationPage.withdraw("p1")
		compare(client.commands.length, 0, "The organization withdraws no proposal")
	}

	// The user reads its own proposals, the organization those it got; another side starts again
	function test_theSideDecidesWhatIsRead(){
		let client = createTemporaryObject(proposalsClientComp, testCase)
		let page = testCase.createOrganizationPage(client, "t1", true)
		page.updateGui()
		compare(client.organizationReads.length, 1)
		compare(client.myReads.length, 0)
		client.organizationReads[0].callback({"proposals": [testCase.proposal("p1", "Pending")], "totalCount": 1}, "")
		compare(page.rows.length, 1)

		page.side = "User"
		compare(page.rows.length, 0, "The rows of the other side are not shown")
		compare(page.__totalCount, 0)
		page.updateGui()
		compare(client.myReads.length, 1)
		compare(client.organizationReads.length, 1)
	}

	function test_theComponentsCompile_data(){
		return [{"tag": "imtauthgui/ContractProposalsPage"}, {"tag": "imtauthgui/UserConnectionsPage"},
			{"tag": "imtauthgui/ContractProposalsApiClient"}, {"tag": "imtauthgui/PersonalSpaceDialog"},
			{"tag": "imtauthgui/TenantEditor"}, {"tag": "imtauthgui/OrganizationEditorDialog"},
			{"tag": "imtguigql/GqlBasedContractProposalsApiClient"}]
	}

	function test_theComponentsCompile(data){
		let component = Qt.createComponent("qrc:/qml/" + data.tag + ".qml")
		compare(component.status, Component.Ready, component.errorString())
	}

	// The abstract client answers every call with an error
	function test_theAbstractClientFails(){
		let component = Qt.createComponent("qrc:/qml/imtauthgui/ContractProposalsApiClient.qml")
		let client = createTemporaryObject(component, testCase)
		let answers = []
		let record = function(data, errorText){ answers.push({"data": data, "errorText": errorText}) }
		client.fetchMyProposals({}, record)
		client.proposeContract("t1", "Supply", "", "", record)
		client.withdrawProposal("p1", record)
		client.fetchProposal("p1", "", record)
		client.fetchOrganizationProposals("t1", {}, record)
		client.acceptProposal("t1", "p1", record)
		client.declineProposal("t1", "p1", "", record)
		compare(answers.length, 7)
		for (let i = 0; i < answers.length; i++) {
			compare(answers[i].data, null)
			verify(answers[i].errorText !== "")
		}
	}

	function test_theStatusTexts(){
		compare(ContractTexts.proposalStatusText("Pending"), "Waiting for the organization")
		compare(ContractTexts.proposalStatusText("Accepted"), "Accepted: the organization prepares the contract")
		compare(ContractTexts.proposalStatusText("Declined"), "Declined")
		compare(ContractTexts.proposalStatusText("Withdrawn"), "Withdrawn")
		compare(ContractTexts.proposalStatusText("Other"), "")
	}

	// --- The requests of the GraphQL client ---

	function createGqlClient(){
		let component = Qt.createComponent("qrc:/qml/imtguigql/GqlBasedContractProposalsApiClient.qml")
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

	function test_theRequestsOfTheUser(){
		let client = testCase.createGqlClient()
		GqlTestTransport.responseBody = '{"data":{"GetMyContractProposals":{"proposals":[{"id":"p1","tenantId":"t1","userId":"u1","name":"Supply","status":"Accepted","contractId":"c1"}],"totalCount":7}}}'
		let result = testCase.sendAndWait(function(done){ client.fetchMyProposals({"text": "su", "pendingOnly": true, "offset": 50, "count": 50}, done) })
		compare(result.request.commandId, "GetMyContractProposals")
		compare(result.request.params.input.text, "su")
		compare(result.request.params.input.pendingOnly, true)
		compare(result.request.params.input.offset, 50)
		compare(result.request.params.input.count, 50)
		compare(result.answer.data.totalCount, 7)
		compare(result.answer.data.proposals[0].status, "Accepted")
		compare(result.answer.data.proposals[0].contractId, "c1")

		GqlTestTransport.responseBody = '{"data":{"ProposeContract":{"proposalId":"p5"}}}'
		result = testCase.sendAndWait(function(done){ client.proposeContract("t1", "Supply", "Deliver weekly", "Hi", done) })
		compare(result.request.commandId, "ProposeContract")
		compare(result.request.params.input.tenantId, "t1")
		compare(result.request.params.input.name, "Supply")
		compare(result.request.params.input.terms, "Deliver weekly")
		compare(result.request.params.input.message, "Hi")
		compare(result.answer.data.proposalId, "p5")

		GqlTestTransport.responseBody = '{"data":{"ProposeContract":{"errorMessage":"The user is not connected to the organization"}}}'
		result = testCase.sendAndWait(function(done){ client.proposeContract("t2", "Supply", "", "", done) })
		compare(result.answer.data, null)
		compare(result.answer.errorText, "The user is not connected to the organization")

		GqlTestTransport.responseBody = '{"data":{"WithdrawContractProposal":{"success":true}}}'
		result = testCase.sendAndWait(function(done){ client.withdrawProposal("p1", done) })
		compare(result.request.commandId, "WithdrawContractProposal")
		compare(result.request.params.input.proposalId, "p1")
		compare(result.answer.data.success, true)
	}

	// The organization only when it is given
	function test_oneProposalWithItsTerms(){
		let client = testCase.createGqlClient()
		GqlTestTransport.responseBody = '{"data":{"GetContractProposal":{"proposal":{"id":"p1","tenantId":"t1","userId":"u1","name":"Supply","terms":"Deliver weekly"}}}}'
		let result = testCase.sendAndWait(function(done){ client.fetchProposal("p1", "", done) })
		compare(result.request.commandId, "GetContractProposal")
		compare(result.request.params.input.proposalId, "p1")
		compare(result.request.params.input.tenantId, undefined)
		compare(result.answer.data.proposal.terms, "Deliver weekly")

		result = testCase.sendAndWait(function(done){ client.fetchProposal("p1", "t1", done) })
		compare(result.request.params.input.tenantId, "t1")
	}

	function test_theRequestsOfTheOrganization(){
		let client = testCase.createGqlClient()
		GqlTestTransport.responseBody = '{"data":{"GetContractProposals":{"proposals":[],"totalCount":0}}}'
		let result = testCase.sendAndWait(function(done){ client.fetchOrganizationProposals("t1", {"text": "ki"}, done) })
		compare(result.request.commandId, "GetContractProposals")
		compare(result.request.params.input.tenantId, "t1")
		compare(result.request.params.input.text, "ki")
		compare(result.request.params.input.pendingOnly, false)
		compare(result.request.params.input.count, 50)
		compare(result.answer.data.totalCount, 0)

		GqlTestTransport.responseBody = '{"data":{"AcceptContractProposal":{"success":true,"contractId":"c7"}}}'
		result = testCase.sendAndWait(function(done){ client.acceptProposal("t1", "p1", done) })
		compare(result.request.commandId, "AcceptContractProposal")
		compare(result.request.params.input.tenantId, "t1")
		compare(result.request.params.input.proposalId, "p1")
		compare(result.answer.data.contractId, "c7")

		// A refusal of the server is an error
		GqlTestTransport.responseBody = '{"data":{"DeclineContractProposal":{"success":false,"errorMessage":"The proposal is not pending"}}}'
		result = testCase.sendAndWait(function(done){ client.declineProposal("t1", "p1", "Not now", done) })
		compare(result.request.commandId, "DeclineContractProposal")
		compare(result.request.params.input.reason, "Not now")
		compare(result.answer.data, null)
		compare(result.answer.errorText, "The proposal is not pending")
	}
}
