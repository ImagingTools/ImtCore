import QtQuick 2.12
import QtTest 1.12
import imtauthgui 1.0
import imtqmltest 1.0
import Acf 1.0
import imtcontrols 1.0

/**
	The contracts of the signed in user in its personal space: the page of the contracts on the side of the user, the
	dialog that answers one by its ID, the sending of the answer, the settings of the personal space with their badges,
	the profile that keeps the account alone, and the requests the GraphQL client sends for them.
*/
TestCase {
	id: testCase

	name: "MyContracts"
	when: windowShown

	// Records what the pages send; the answers are given by the test
	Component {
		id: contractsClientComp

		QtObject {
			property var requests: []
			property var termReads: []
			property var answers: []

			signal commandSucceeded(string command, string contractId, int revision)
			signal commandFailed(string command, string errorMessage)
			signal contractNotified(string contractId, string tenantId, string sourceUserId, string sourceUserName)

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
		id: connectionsClientComp

		QtObject {
			property var requestReads: []

			function fetchMyConnectionRequests(request, callback){
				requestReads.push({"request": request, "callback": callback})
			}
			function fetchMyConnections(request, callback){}
		}
	}

	Component {
		id: proposalsClientComp

		QtObject {
			function fetchMyProposals(request, callback){}
		}
	}

	Component {
		id: pageComp

		TenantContractsPage {
			side: "User"
			width: 900
			height: 600
		}
	}

	Component {
		id: senderComp

		ContractAnswerSender {}
	}

	Component {
		id: answerDialogComp

		ContractAnswerDialog {
			property var chosen: []
			onAnswerChosen: chosen.push({"contractId": contractId, "revision": revision, "isAccepted": isAccepted, "comment": comment})
		}
	}

	Component {
		id: personalSpaceComp

		PersonalSpaceDialog {}
	}

	Component {
		id: profileComp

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

	function useDialogs(){
		testCase.previousStyle = {"dialogDecorator": Style.dialogDecorator, "buttonDecorator": Style.buttonDecorator,
			"textEditDecorator": Style.textEditDecorator}
		Style.dialogDecorator = dialogDecoratorComp
		Style.buttonDecorator = buttonDecoratorComp
		Style.textEditDecorator = textEditDecoratorComp
		createTemporaryObject(dialogViewComp, testCase.parent)
	}

	// Whether the button of the dialog is enabled; null without the button
	function buttonEnabled(dialog, buttonId){
		for (let i = 0; i < dialog.buttonsModel.count; i++) {
			if (dialog.buttonsModel.get(i).id === buttonId)
				return dialog.buttonsModel.get(i).enabled
		}
		return null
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

	function lastRequest(client){
		return client.requests[client.requests.length - 1]
	}

	function buildPage(client){
		let page = createTemporaryObject(pageComp, testCase.parent, {"contractsApiClient": client})
		verify(page)
		// The page reads the list after its bindings settled
		wait(0)
		verify(client.requests.length > 0)
		return page
	}

	// --- The page of the contracts, side "User" ---

	function test_theContractsOfTheUserAreReadAPortionAtATime(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let page = testCase.buildPage(client)
		let read = testCase.lastRequest(client)
		compare(read.request, {"text": "", "state": "", "offset": 0, "count": 50})

		let counts = []
		page.unansweredCountRead.connect(function(count){ counts.push(count) })
		// A whole portion of a longer list: the next one is offered
		let portion = [
				testCase.contract("c1", "Active", "Pending", true),
				testCase.contract("c2", "Signed", "Pending", false),
				testCase.contract("c3", "Active", "Accepted", true),
				testCase.contract("c4", "Active", "Declined", false),
				testCase.contract("c5", "Expired", "Pending", true)]
		for (let i = portion.length; i < 50; i++)
			portion.push(testCase.contract("f" + i, "Active", "Accepted", true))
		read.callback({"contracts": portion, "totalCount": 120, "unansweredCount": 2}, "")
		let rows = page.effectiveModel
		compare(rows.length, 50)
		compare(rows[0].title, "N-c1 Terms c1")
		compare(rows[0].organizationName, "Acme")
		compare(rows[0].answerText, "Waiting for your answer")
		compare(rows[1].answerText, "In force, you may refuse it")
		compare(rows[2].answerText, "Accepted")
		compare(rows[2].answered, "05.01.2027")
		compare(rows[3].answerText, "Refused")
		compare(rows[4].answerText, "Not answered")
		verify(rows[0].isReadOnly, "The user changes no contract")
		compare(page.unansweredCount, 2)
		compare(counts, [2], "The badge follows the read")
		verify(page.dataProvider.hasMore)
		verify(!page.showCreateButton, "The user makes no contract")
		verify(!page.canDelete, "The user removes no contract")
	}

	function test_theAnswerFilterIsAskedFromTheServer(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let page = testCase.buildPage(client)
		testCase.lastRequest(client).callback({"contracts": testCase.contracts(3, 1), "totalCount": 3, "unansweredCount": 3}, "")
		let readsBefore = client.requests.length
		page.answerState = "Pending"
		wait(0)
		verify(client.requests.length > readsBefore)
		compare(testCase.lastRequest(client).request.state, "Pending")
		compare(testCase.lastRequest(client).request.offset, 0)
	}

	// A contract is opened by its ID, from the list and from a notification
	function test_aContractOpensTheAnswerDialog(){
		testCase.useDialogs()
		let client = createTemporaryObject(contractsClientComp, testCase)
		let page = testCase.buildPage(client)
		testCase.lastRequest(client).callback({"contracts": testCase.contracts(1, 1), "totalCount": 1, "unansweredCount": 1}, "")

		page.openItem("c1")
		tryCompare(ModalDialogManager, "count", 1)
		let dialog = ModalDialogManager.topItem
		compare(dialog.contractId, "c1")
		tryVerify(function(){ return client.termReads.length === 1 }, 3000, "The contract is read when it opens")
		compare(client.termReads[0].contractId, "c1")
		ModalDialogManager.closeDialog()

		let handled = 0
		page.contractOpenHandled.connect(function(){ handled++ })
		page.contractToOpenId = "c7"
		tryCompare(ModalDialogManager, "count", 1)
		compare(ModalDialogManager.topItem.contractId, "c7")
		compare(handled, 1)
	}

	// The answer chosen in the dialog is sent, and the list is read again after it
	function test_theAnswerOfTheDialogIsSentAndTheListReadAgain(){
		testCase.useDialogs()
		let client = createTemporaryObject(contractsClientComp, testCase)
		let page = testCase.buildPage(client)
		testCase.lastRequest(client).callback({"contracts": testCase.contracts(1, 1), "totalCount": 1, "unansweredCount": 1}, "")

		page.openItem("c1")
		tryCompare(ModalDialogManager, "count", 1)
		let dialog = ModalDialogManager.topItem
		tryVerify(function(){ return client.termReads.length === 1 }, 3000)
		client.termReads[0].callback({"contract": {"id": "c1", "terms": "Be nice", "revision": 6},
			"myContract": testCase.contract("c1", "Active", "Pending", true)}, "")
		dialog.finished(Enums.yes)
		compare(client.answers.length, 1)
		compare(client.answers[0].contractId, "c1")
		compare(client.answers[0].revision, 6)
		compare(client.answers[0].isAccepted, true)

		let readsBefore = client.requests.length
		client.answers[0].callback({"revision": 7}, "")
		tryVerify(function(){ return client.requests.length > readsBefore }, 3000, "The list is read again")
	}

	// --- The answer dialog ---

	function openAnswerDialog(client, contractId){
		testCase.useDialogs()
		ModalDialogManager.openDialog(answerDialogComp, {"apiClient": client, "contractId": contractId})
		tryCompare(ModalDialogManager, "count", 1)
		tryVerify(function(){ return client.termReads.length === 1 }, 3000, "The contract is read when it opens")
		return ModalDialogManager.topItem
	}

	// The answers appear with the terms and with the row of the contract they are given to
	function test_theAnswersAppearWithTheTerms(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let dialog = testCase.openAnswerDialog(client, "c1")
		compare(client.termReads[0].contractId, "c1")
		compare(testCase.buttonEnabled(dialog, Enums.yes), null, "No answer before the terms")
		compare(testCase.buttonEnabled(dialog, Enums.no), null)
		compare(testCase.buttonEnabled(dialog, Enums.cancel), true)

		client.termReads[0].callback({"contract": {"id": "c1", "terms": "Be nice", "description": "Supply", "revision": 6},
			"myContract": testCase.contract("c1", "Active", "Pending", true)}, "")
		compare(dialog.contract.organizationName, "Acme", "The row comes with the terms")
		compare(testCase.buttonEnabled(dialog, Enums.yes), true)
		compare(testCase.buttonEnabled(dialog, Enums.no), false, "A refusal waits for its reason")
		compare(findChild(dialog.contentItem, "ContractAnswerTerms").text, "Be nice")
		compare(findChild(dialog.contentItem, "ContractAnswerDescription").text, "Supply")
		compare(findChild(dialog.contentItem, "ContractAnswerOrganization").text, "Organization: Acme")

		findChild(dialog.contentItem, "ContractAnswerReason").text = "Not for me"
		compare(testCase.buttonEnabled(dialog, Enums.no), true)
		dialog.finished(Enums.no)
		compare(dialog.chosen.length, 1)
		compare(dialog.chosen[0], {"contractId": "c1", "revision": 6, "isAccepted": false, "comment": "Not for me"})
	}

	function test_whatTheUserMayAnswer_data(){
		return [
			{"tag": "asked, in force", "contract": ["Active", "Pending", true], "accept": true, "refuse": true},
			{"tag": "not asked", "contract": ["Signed", "Pending", false], "accept": false, "refuse": true},
			{"tag": "refused before", "contract": ["Active", "Declined", false], "accept": true, "refuse": false},
			{"tag": "accepted", "contract": ["Active", "Accepted", true], "accept": false, "refuse": true},
			{"tag": "ended", "contract": ["Expired", "Pending", true], "accept": false, "refuse": false},
			{"tag": "terminated", "contract": ["Terminated", "Accepted", true], "accept": false, "refuse": false}]
	}

	function test_whatTheUserMayAnswer(data){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let dialog = testCase.openAnswerDialog(client, "c1")
		client.termReads[0].callback({"contract": {"id": "c1", "terms": "", "revision": 1},
			"myContract": testCase.contract("c1", data.contract[0], data.contract[1], data.contract[2])}, "")
		compare(testCase.buttonEnabled(dialog, Enums.yes) !== null, data.accept)
		compare(testCase.buttonEnabled(dialog, Enums.no) !== null, data.refuse)
		compare(dialog.canRefuse, data.refuse)
	}

	// A contract the user may not read shows why, and gives no answer
	function test_aContractNotReadGivesNoAnswer(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let dialog = testCase.openAnswerDialog(client, "c9")
		client.termReads[0].callback(null, "The contract does not concern the user")
		compare(testCase.buttonEnabled(dialog, Enums.yes), null)
		compare(testCase.buttonEnabled(dialog, Enums.no), null)
		compare(findChild(dialog.contentItem, "ContractAnswerTerms").text, "The contract could not be read.")
		dialog.finished(Enums.yes)
		compare(dialog.chosen.length, 0)
	}

	// --- The sending of the answer ---

	function test_theAnswerIsSentOnce(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let sender = createTemporaryObject(senderComp, testCase, {"apiClient": client})
		let finished = 0
		sender.answerFinished.connect(function(){ finished++ })

		// A refusal needs its reason
		sender.send("c1", 4, false, "  ")
		compare(client.answers.length, 0)
		sender.send("", 4, true, "")
		compare(client.answers.length, 0, "No contract, no answer")

		sender.send("c1", 4, false, "  Not for me ")
		compare(client.answers.length, 1)
		compare(client.answers[0].comment, "Not for me")
		verify(sender.busy)
		sender.send("c1", 4, true, "")
		compare(client.answers.length, 1, "Another answer waits for the first")

		client.answers[0].callback(null, "The contract was changed")
		verify(!sender.busy, "A refusal frees the sender")
		compare(finished, 1, "The owner reads its lists again also after a failure")

		sender.send("c1", 5, true, "ignored")
		compare(client.answers[1].isAccepted, true)
		compare(client.answers[1].revision, 5)
		compare(client.answers[1].comment, "", "An acceptance gives no comment")
		client.answers[1].callback({"revision": 5}, "")
		compare(finished, 2)
	}

	// --- The settings of the personal space ---

	function requestWithCount(reads, count){
		for (let i = 0; i < reads.length; i++) {
			if (reads[i].request.count === count)
				return reads[i]
		}
		return null
	}

	function openPersonalSpace(properties){
		testCase.useDialogs()
		ModalDialogManager.openDialog(personalSpaceComp, properties)
		tryCompare(ModalDialogManager, "count", 1)
		let dialog = ModalDialogManager.topItem
		tryVerify(function(){ return dialog.contentItem && findChild(dialog.contentItem, "personalSpacePages") !== null }, 3000)
		// The pages are made once the dialog has its transports
		let pages = findChild(dialog.contentItem, "personalSpacePages")
		tryVerify(function(){ return pages.getIndexById("ContractsGroup") >= 0 }, 3000)
		return dialog
	}

	function test_thePersonalSpaceHasTheRelationsWithTheirBadges(){
		let contracts = createTemporaryObject(contractsClientComp, testCase)
		let connections = createTemporaryObject(connectionsClientComp, testCase)
		let dialog = testCase.openPersonalSpace({"contractsApiClient": contracts, "connectionsApiClient": connections,
			"proposalsApiClient": createTemporaryObject(proposalsClientComp, testCase)})
		let pages = findChild(dialog.contentItem, "personalSpacePages")
		verify(pages.getIndexById("PartnersGroup") >= 0)
		verify(pages.getIndexById("Organizations") >= 0)
		verify(pages.getIndexById("ContractsGroup") >= 0)
		verify(pages.getIndexById("Contracts") >= 0)
		verify(pages.getIndexById("ContractProposals") >= 0)

		// The badges ask for the counts only: the contracts to answer and the invitations of the organizations
		let contractsCount = testCase.requestWithCount(contracts.requests, 0)
		verify(contractsCount !== null)
		contractsCount.callback({"contracts": [], "totalCount": 4, "unansweredCount": 3}, "")
		compare(pages.pagesModel.get(pages.getIndexById("Contracts")).badge, "3")
		let invitationsCount = testCase.requestWithCount(connections.requestReads, 0)
		verify(invitationsCount !== null)
		compare(invitationsCount.request.toAnswerOnly, true)
		invitationsCount.callback({"requests": [], "totalCount": 2}, "")
		compare(pages.pagesModel.get(pages.getIndexById("Organizations")).badge, "2")
	}

	// A page without its client is not offered
	function test_aPageWithoutItsClientIsNotOffered(){
		let dialog = testCase.openPersonalSpace({"contractsApiClient": createTemporaryObject(contractsClientComp, testCase)})
		let pages = findChild(dialog.contentItem, "personalSpacePages")
		verify(pages.getIndexById("Contracts") >= 0)
		compare(pages.getIndexById("Organizations"), -1)
		compare(pages.getIndexById("ContractProposals"), -1)
	}

	// A user put into a contract learns it by its own notification: the open list reads its contracts again
	function test_aNotifiedContractAppearsInTheOpenList(){
		let contracts = createTemporaryObject(contractsClientComp, testCase)
		let dialog = testCase.openPersonalSpace({"contractsApiClient": contracts, "initialPageId": "Contracts"})
		let pages = findChild(dialog.contentItem, "personalSpacePages")
		tryCompare(pages, "currentIndex", pages.getIndexById("Contracts"))
		let listRead = null
		tryVerify(function(){ listRead = testCase.requestWithCount(contracts.requests, 50); return listRead !== null })
		listRead.callback({"contracts": [], "totalCount": 0, "unansweredCount": 0}, "")
		const readsBefore = contracts.requests.length

		Events.sendEvent("NotificationsReceived", [{"typeId": "imtauth.ContractTermsOffered", "subjectTypeId": "UserContract", "subjectId": "c7"}])
		wait(0)
		let reads = contracts.requests.slice(readsBefore).filter(function(r){ return r.request.count > 0 })
		compare(reads.length, 1, "The list is read again")
		reads[0].callback({"contracts": [testCase.contract("c7", "Active", "Pending", true)], "totalCount": 1, "unansweredCount": 1}, "")
		compare(pages.pagesModel.get(pages.getIndexById("Contracts")).badge, "1")
	}

	// The contract of a notification opens on the page of the contracts
	function test_theContractOfANotificationOpensOnItsPage(){
		let contracts = createTemporaryObject(contractsClientComp, testCase)
		let dialog = testCase.openPersonalSpace({"contractsApiClient": contracts, "contractToOpenId": "c5"})
		let pages = findChild(dialog.contentItem, "personalSpacePages")
		tryCompare(pages, "currentIndex", pages.getIndexById("Contracts"))
		tryCompare(ModalDialogManager, "count", 2)
		compare(ModalDialogManager.topItem.contractId, "c5")
		compare(dialog.contractToOpenId, "", "The contract is opened once")
	}

	// --- The profile ---

	// The relations with organizations left the profile: it keeps the account alone
	function test_theProfileIsTheAccountAlone(){
		let view = createTemporaryObject(profileComp, testCase.parent)
		verify(view)
		let pages = findChild(view, "profilePages")
		verify(pages.getIndexById("General") >= 0)
		verify(pages.getIndexById("AccessTokens") >= 0)
		verify(pages.getIndexById("Access") >= 0)
		compare(pages.getIndexById("Contracts"), -1)
		compare(pages.getIndexById("Organizations"), -1)
		compare(pages.getIndexById("Proposals"), -1)
	}

	function test_theComponentsCompile_data(){
		return [{"tag": "TenantContractsPage"}, {"tag": "ContractAnswerDialog"}, {"tag": "ContractAnswerSender"},
			{"tag": "PersonalSpaceDialog"}, {"tag": "ProfileView"}, {"tag": "UserPanel"}]
	}

	function test_theComponentsCompile(data){
		let component = Qt.createComponent("qrc:/qml/imtauthgui/" + data.tag + ".qml")
		compare(component.status, Component.Ready, component.errorString())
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

	// The terms come with the row of the contract, so a notification opens it by its ID alone
	function test_theTermsAndTheAnswerOfAContract(){
		let client = testCase.createGqlClient()
		GqlTestTransport.responseBody = '{"data":{"GetMyContract":{"contract":{"id":"c1","productId":"P","terms":"Be nice","revision":6},'
			+ '"myContract":{"id":"c1","organizationName":"Acme","state":"Active","isAnswerAsked":true,"memberState":"Pending"}}}}'

		let read = null
		client.fetchMyContract("c1", function(data, errorText){
			read = data
		})
		tryVerify(function(){ return read !== null })
		let request = GqlTestTransport.parseLastRequest()
		verify(request.parsed, "server-side parser rejected: " + GqlTestTransport.lastRequestBody)
		compare(request.commandId, "GetMyContract")
		compare(request.params.input.contractId, "c1")
		compare(read.contract.terms, "Be nice")
		compare(read.contract.revision, 6)
		compare(read.myContract.organizationName, "Acme")
		compare(read.myContract.isAnswerAsked, true)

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
