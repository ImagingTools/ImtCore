import QtQuick 2.12
import QtTest 1.12
import imtauthgui 1.0
import imtqmltest 1.0
import Acf 1.0
import imtcontrols 1.0

/**
	The contracts of the signed in user in the profile: the page read a page at a time, the answers, the badge of the
	contracts to answer, and the requests the GraphQL client sends for them.
*/
TestCase {
	id: testCase

	name: "ProfileContracts"
	when: windowShown

	// Records what the page sends; the answers are given by the test
	Component {
		id: contractsClientComp

		QtObject {
			property var requests: []
			property var termReads: []
			property var answers: []

			function fetchMyContracts(request, callback){
				requests.push({"request": request, "callback": callback})
			}
			function fetchMyContract(contractId, callback){
				termReads.push({"contractId": contractId, "callback": callback})
			}
			function answerMyContract(contractId, revision, isAccepted, comment, callback){
				answers.push({"contractId": contractId, "revision": revision, "isAccepted": isAccepted, "comment": comment, "callback": callback})
			}
		}
	}

	Component {
		id: pageComp

		ProfileContractsPage {}
	}

	Component {
		id: viewComp

		ProfileView {
			width: 900
			height: 600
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

	// Whether the button of the dialog is enabled; null without the button
	function buttonEnabled(dialog, buttonId){
		for (let i = 0; i < dialog.buttonsModel.count; i++) {
			if (dialog.buttonsModel.get(i).id === buttonId)
				return dialog.buttonsModel.get(i).enabled
		}
		return null
	}

	function createPage(client){
		let page = createTemporaryObject(pageComp, testCase, {"apiClient": client, "width": 900, "height": 600})
		verify(page)
		return page
	}

	function contract(id, state, memberState, isAnswerAsked){
		return {"id": id, "number": "N-" + id, "name": "Terms " + id, "organizationId": "t1", "organizationName": "Acme",
			"state": state, "revision": 4, "isInAudience": true, "isAnswerAsked": isAnswerAsked, "memberState": memberState,
			"answeredAt": memberState === "Pending" ? "" : "2027-01-05T10:00:00Z", "effectiveStart": "2027-01-01T00:00:00Z"}
	}

	function contracts(count, firstNumber){
		let result = []
		for (let i = 0; i < count; i++)
			result.push(testCase.contract("c" + (firstNumber + i), "Active", "Pending", true))
		return result
	}

	// --- The page ---

	function test_theContractsAreReadAPageAtATime(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let page = createPage(client)
		page.updateGui()
		compare(client.requests.length, 1)
		compare(client.requests[0].request, {"text": "", "state": "", "offset": 0, "count": 50})

		client.requests[0].callback({"contracts": [
				testCase.contract("c1", "Active", "Pending", true),
				testCase.contract("c2", "Signed", "Pending", false),
				testCase.contract("c3", "Active", "Accepted", true),
				testCase.contract("c4", "Active", "Declined", false),
				testCase.contract("c5", "Expired", "Pending", true)],
			"totalCount": 120, "unansweredCount": 2}, "")
		compare(page.contractRows.length, 5)
		compare(page.unansweredCount, 2)
		compare(page.contractRows[0].name, "N-c1 · Terms c1")
		compare(page.contractRows[0].organization, "Acme")
		compare(page.contractRows[0].answer, "Waiting for your answer")
		compare(page.contractRows[1].answer, "In force, you may refuse it")
		compare(page.contractRows[2].answer, "Accepted")
		compare(page.contractRows[3].answer, "Declined")
		compare(page.contractRows[4].answer, "Not answered")
		compare(page.contractRows[2].answered, "05.01.2027")
		compare(page.contractOf("c2").revision, 4)
		compare(page.contractOf("unknown"), null)

		// The search and the answer start from the first page; the same filter reads nothing again
		page.__offset = 50
		page.setFilter("acme", "Pending")
		compare(client.requests[1].request, {"text": "acme", "state": "Pending", "offset": 0, "count": 50})
		page.setFilter("acme", "Pending")
		compare(client.requests.length, 2)
	}

	function test_aPagePastTheEndReadsTheLastOne(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let page = createPage(client)
		page.__offset = 100
		page.updateGui()
		client.requests[0].callback({"contracts": [], "totalCount": 60, "unansweredCount": 0}, "")
		compare(client.requests.length, 2)
		compare(client.requests[1].request.offset, 50)
	}

	function test_anAnswerOfAnotherClientIsDropped(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let other = createTemporaryObject(contractsClientComp, testCase)
		let page = createPage(client)
		page.updateGui()
		page.apiClient = other
		client.requests[0].callback({"contracts": testCase.contracts(3, 1), "totalCount": 3, "unansweredCount": 3}, "")
		compare(page.contractRows.length, 0, "The contracts of the client before are not shown")
	}

	// A failed read leaves no rows of before
	function test_aFailedReadShowsNothing(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let page = createPage(client)
		page.updateGui()
		client.requests[0].callback({"contracts": testCase.contracts(2, 1), "totalCount": 2, "unansweredCount": 2}, "")
		page.updateGui()
		client.requests[1].callback(null, "")
		compare(page.contractRows.length, 0)
		compare(page.__totalCount, 0)
	}

	function test_whatTheUserMayAnswer(){
		let page = createPage(createTemporaryObject(contractsClientComp, testCase))
		verify(page.canAccept(testCase.contract("c", "Active", "Pending", true)))
		verify(page.canRefuse(testCase.contract("c", "Active", "Pending", true)))
		verify(!page.canAccept(testCase.contract("c", "Signed", "Pending", false)), "A contract without the acceptance is not accepted")
		verify(page.canRefuse(testCase.contract("c", "Signed", "Pending", false)), "but it may be refused")
		verify(page.canAccept(testCase.contract("c", "Active", "Declined", false)), "A refusal may be taken back")
		verify(!page.canRefuse(testCase.contract("c", "Active", "Declined", false)))
		verify(!page.canAccept(testCase.contract("c", "Active", "Accepted", true)))
		verify(page.canRefuse(testCase.contract("c", "Active", "Accepted", true)))
		verify(!page.canAccept(testCase.contract("c", "Expired", "Pending", true)), "An ended contract is answered no more")
		verify(!page.canRefuse(testCase.contract("c", "Terminated", "Accepted", true)))
		verify(!page.canAccept(null))
		verify(!page.canRefuse(null))
	}

	function test_theAnswerIsSentOnceAndTheListIsReadAgain(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let page = createPage(client)
		page.updateGui()
		client.requests[0].callback({"contracts": testCase.contracts(1, 1), "totalCount": 1, "unansweredCount": 1}, "")

		// A refusal needs its reason
		page.answer(page.contractOf("c1"), false, "  ")
		compare(client.answers.length, 0)

		page.answer(page.contractOf("c1"), false, "  Not for me ")
		compare(client.answers.length, 1)
		compare(client.answers[0].contractId, "c1")
		compare(client.answers[0].revision, 4)
		compare(client.answers[0].isAccepted, false)
		compare(client.answers[0].comment, "Not for me")
		verify(page.answering)

		// Another answer waits for the first
		page.answer(page.contractOf("c1"), true, "")
		compare(client.answers.length, 1)

		client.answers[0].callback({"revision": 4}, "")
		verify(!page.answering)
		compare(client.requests.length, 2, "The list is read again")

		page.answer({"id": "c1", "revision": 5}, true, "ignored")
		compare(client.answers[1].isAccepted, true)
		compare(client.answers[1].revision, 5)
		compare(client.answers[1].comment, "", "An acceptance gives no comment")
		client.answers[1].callback(null, "The contract was changed")
		verify(!page.answering)

		page.answer(null, true, "")
		compare(client.answers.length, 2)
	}

	function test_theContractIsAcceptedOnceItsTermsAreRead(){
		testCase.previousStyle = {"dialogDecorator": Style.dialogDecorator, "buttonDecorator": Style.buttonDecorator,
			"textEditDecorator": Style.textEditDecorator}
		Style.dialogDecorator = dialogDecoratorComp
		Style.buttonDecorator = buttonDecoratorComp
		Style.textEditDecorator = textEditDecoratorComp
		createTemporaryObject(dialogViewComp, testCase.parent)

		let client = createTemporaryObject(contractsClientComp, testCase)
		let page = createPage(client)
		page.updateGui()
		client.requests[0].callback({"contracts": testCase.contracts(1, 1), "totalCount": 1, "unansweredCount": 1}, "")

		page.openContract("c1")
		tryCompare(ModalDialogManager, "count", 1)
		tryVerify(function(){ return client.termReads.length === 1 }, 3000, "The terms are read when the contract opens")
		let dialog = ModalDialogManager.topItem
		compare(testCase.buttonEnabled(dialog, Enums.yes), false, "The answer waits for the terms")
		compare(testCase.buttonEnabled(dialog, Enums.no), false, "A refusal waits for its reason")

		client.termReads[0].callback({"id": "c1", "terms": "Be nice", "revision": 6}, "")
		compare(testCase.buttonEnabled(dialog, Enums.yes), true, "The terms read, the contract is accepted")

		dialog.finished(Enums.yes)
		compare(client.answers.length, 1)
		compare(client.answers[0].isAccepted, true)
		compare(client.answers[0].revision, 6, "The answer goes to the revision read")
	}

	function test_theComponentsCompile_data(){
		return [{"tag": "ProfileContractsPage"}, {"tag": "ProfileView"}]
	}

	function test_theComponentsCompile(data){
		let component = Qt.createComponent("qrc:/qml/imtauthgui/" + data.tag + ".qml")
		compare(component.status, Component.Ready, component.errorString())
	}

	// --- The profile ---

	function requestWithCount(client, count){
		for (let i = 0; i < client.requests.length; i++) {
			if (client.requests[i].request.count === count)
				return client.requests[i]
		}
		return null
	}

	// The dialog of the profile gives the page after the view is built
	function test_thePageAskedForLaterIsShown(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let view = createTemporaryObject(viewComp, testCase.parent, {"contractsApiClient": client})
		let pages = findChild(view, "profilePages")
		compare(pages.currentIndex, 0, "The first page without a wish")
		view.initialPageId = "Contracts"
		compare(pages.currentIndex, pages.getIndexById("Contracts"))
	}

	function test_theProfileOpensOnItsContractsWithTheirBadge(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let view = createTemporaryObject(viewComp, testCase.parent, {"contractsApiClient": client, "initialPageId": "Contracts"})
		verify(view)
		let pages = findChild(view, "profilePages")
		verify(pages)
		let index = pages.getIndexById("Contracts")
		verify(index >= 0, "The profile has the contracts")
		compare(pages.currentIndex, index, "and opens on them")

		// The badge asks for the count only
		let countRequest = testCase.requestWithCount(client, 0)
		verify(countRequest !== null)
		countRequest.callback({"contracts": [], "totalCount": 4, "unansweredCount": 3}, "")
		compare(pages.pagesModel.get(index).badge, "3")

		// The page shown reads its first page; its count follows the answers
		tryVerify(function(){ return testCase.requestWithCount(client, 50) !== null })
		testCase.requestWithCount(client, 50).callback({"contracts": testCase.contracts(1, 1), "totalCount": 1, "unansweredCount": 0}, "")
		compare(pages.pagesModel.get(index).badge, "")
	}

	function test_theProfileOpensOnItsFirstPageByDefault(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let view = createTemporaryObject(viewComp, testCase.parent, {"contractsApiClient": client})
		verify(view)
		compare(findChild(view, "profilePages").currentIndex, 0)
		wait(50)
		compare(testCase.requestWithCount(client, 50), null, "The contracts are read when they are shown")
	}

	// --- The requests of the GraphQL client ---

	function createGqlClient(){
		let component = Qt.createComponent("qrc:/qml/imtguigql/GqlBasedContractsApiClient.qml")
		compare(component.status, Component.Ready, component.errorString())
		let client = createTemporaryObject(component, testCase)
		verify(client !== null)
		GqlTestTransport.reset()
		return client
	}

	// No organization is sent: the contracts are the user's from every one; no answer state is every answer
	function test_theListRequestSendsTheStateOnlyWhenChosen(){
		let client = testCase.createGqlClient()
		GqlTestTransport.responseBody = '{"data":{"GetMyContracts":{"contracts":[{"id":"c1","name":"Terms","organizationName":"Acme","memberState":"Pending","isAnswerAsked":true}],"totalCount":1,"unansweredCount":1}}}'

		let answer = null
		client.fetchMyContracts({"text": "ac", "state": "", "offset": 50, "count": 50}, function(data, errorText){
			answer = {"data": data, "errorText": errorText}
		})
		tryVerify(function(){ return answer !== null })
		let request = GqlTestTransport.parseLastRequest()
		verify(request.parsed, "server-side parser rejected: " + GqlTestTransport.lastRequestBody)
		compare(request.commandId, "GetMyContracts")
		compare(request.params.input.text, "ac")
		compare(request.params.input.offset, 50)
		compare(request.params.input.count, 50)
		let query = JSON.parse(GqlTestTransport.lastRequestBody).query
		verify(!/state|tenantId/.test(query), query)
		compare(answer.data.unansweredCount, 1)
		compare(answer.data.contracts[0].organizationName, "Acme")

		// The count alone, a chosen answer
		client.fetchMyContracts({"state": "Accepted", "count": 0}, function(data, errorText){})
		request = GqlTestTransport.parseLastRequest()
		verify(request.parsed, "server-side parser rejected: " + GqlTestTransport.lastRequestBody)
		compare(request.params.input.state, "Accepted")
		compare(request.params.input.count, 0)
	}

	function test_theTermsAndTheAnswerOfAContract(){
		let client = testCase.createGqlClient()
		GqlTestTransport.responseBody = '{"data":{"GetMyContract":{"contract":{"id":"c1","productId":"P","terms":"Be nice","revision":6}}}}'

		let terms = null
		client.fetchMyContract("c1", function(data, errorText){
			terms = data
		})
		tryVerify(function(){ return terms !== null })
		let request = GqlTestTransport.parseLastRequest()
		verify(request.parsed, "server-side parser rejected: " + GqlTestTransport.lastRequestBody)
		compare(request.commandId, "GetMyContract")
		compare(request.params.input.contractId, "c1")
		compare(terms.terms, "Be nice")
		compare(terms.revision, 6)

		GqlTestTransport.responseBody = '{"data":{"AnswerMyContract":{"success":true,"contractId":"c1","revision":6}}}'
		let answer = null
		client.answerMyContract("c1", 6, false, "Not for me", function(data, errorText){
			answer = data
		})
		tryVerify(function(){ return answer !== null })
		request = GqlTestTransport.parseLastRequest()
		verify(request.parsed, "server-side parser rejected: " + GqlTestTransport.lastRequestBody)
		compare(request.commandId, "AnswerMyContract")
		compare(request.params.input.contractId, "c1")
		compare(request.params.input.revision, 6)
		compare(request.params.input.isAccepted, false)
		compare(request.params.input.comment, "Not for me")
		compare(answer.revision, 6)

		// A refusal of the server is an error
		GqlTestTransport.responseBody = '{"data":{"AnswerMyContract":{"success":false,"errorMessage":"The contract does not concern the user"}}}'
		let failure = null
		client.answerMyContract("c2", 1, true, "", function(data, errorText){
			failure = {"data": data, "errorText": errorText}
		})
		tryVerify(function(){ return failure !== null })
		compare(failure.data, null)
		compare(failure.errorText, "The contract does not concern the user")

		GqlTestTransport.responseBody = '{"data":{"GetMyContract":{"errorMessage":"The contract does not concern the user"}}}'
		let missing = null
		client.fetchMyContract("c2", function(data, errorText){
			missing = {"data": data, "errorText": errorText}
		})
		tryVerify(function(){ return missing !== null })
		compare(missing.data, null)
		compare(missing.errorText, "The contract does not concern the user")
	}
}
