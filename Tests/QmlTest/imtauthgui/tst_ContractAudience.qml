import QtQuick 2.12
import QtTest 1.12
import imtauthgui 1.0
import imtqmltest 1.0
import Acf 1.0
import imtcontrols 1.0

/**
	The contracts with lists of users: the party of the list in the card, the page of the list read a page at a time,
	and the requests the GraphQL client sends for it.
*/
TestCase {
	id: testCase

	name: "ContractAudience"
	when: windowShown

	// Records what the card and the page send; the answers are given by the test
	Component {
		id: contractsClientComp

		QtObject {
			property var contract: null
			property var privateInfo: null
			property var partyRoles: []
			property var contractTypes: []
			property Component contractCommandsControllerComp: null
			property var contractReply: null
			property int contractReads: 0
			property var lastDraft: null
			property var audienceRequests: []
			property var changes: []

			signal commandSucceeded(string command, string contractId, int revision)
			signal commandFailed(string command, string errorMessage)
			signal contractNotified(string contractId, string tenantId, string sourceUserId, string sourceUserName)
			signal partyRolesReceived()
			signal contractTypesReceived()

			function fetchPartyRoles(tenantId, includeArchived){}
			function fetchContractTypes(tenantId, includeArchived){}
			function fetchContract(tenantId, contractId, callback){ contractReply = callback; contractReads++ }
			function fetchEvents(tenantId, contractId, request, callback){}
			function fetchContractMembers(tenantId, contractId, offset, count, callback){}
			function deliverContract(){ contractReply({"contract": contract, "privateInfo": privateInfo}, "") }
			function createContract(tenantId, draft){ lastDraft = draft }
			function updateContract(tenantId, contractId, revision, draft){ lastDraft = draft }

			function fetchContractAudience(tenantId, contractId, request, callback){
				audienceRequests.push({"query": [tenantId, contractId], "request": request, "callback": callback})
			}
			function addContractAudience(tenantId, contractId, change, callback){
				changes.push({"command": "Add", "query": [tenantId, contractId], "change": change, "callback": callback})
			}
			function importContractAudience(tenantId, contractId, text, acceptanceRequired, callback){
				changes.push({"command": "Import", "text": text, "acceptanceRequired": acceptanceRequired, "callback": callback})
			}
			function removeContractAudience(tenantId, contractId, userIds, callback){
				changes.push({"command": "Remove", "userIds": userIds, "callback": callback})
			}
		}
	}

	Component {
		id: stateManagerComp

		QtObject {
			property bool canViewContracts: true
			property bool canViewOrganizationGroups: true
			property bool canChangeOrganizationGroups: true
			property bool canEditContracts: true
			property bool canApproveContracts: true
			property bool canSignContracts: true
			property bool canGiveContractPermissions: true
			property bool canDistributeContractPermissions: true

			function hasAnyPermission(permissionIds) {
				return canViewContracts
			}
		}
	}

	Component {
		id: viewComp

		ContractView {
			width: 900
			height: 700
		}
	}

	Component {
		id: pageComp

		ContractAudiencePage {}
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

	// The styles a dialog test replaced, given back when its dialogs are closed
	property var previousStyle: null

	function init(){
		failOnWarning(/ReferenceError|TypeError/)
	}

	function cleanup(){
		while (ModalDialogManager.count > 0)
			ModalDialogManager.closeDialog()
		if (testCase.previousStyle) {
			wait(50)
			Style.dialogDecorator = testCase.previousStyle.dialogDecorator
			Style.buttonDecorator = testCase.previousStyle.buttonDecorator
			testCase.previousStyle = null
		}
	}

	function useDialogs(){
		testCase.previousStyle = {"dialogDecorator": Style.dialogDecorator, "buttonDecorator": Style.buttonDecorator}
		Style.dialogDecorator = dialogDecoratorComp
		Style.buttonDecorator = buttonDecoratorComp
		createTemporaryObject(dialogViewComp, testCase.parent)
	}

	function createView(client, contractId, stateValues){
		let view = createTemporaryObject(viewComp, testCase.parent, {"tenantId": "me", "tenantName": "Me", "contractId": contractId,
			"contractsApiClient": client, "stateManager": createTemporaryObject(stateManagerComp, testCase, stateValues || {})})
		verify(view !== null, "The card is created")
		view.start()
		return view
	}

	function storedContract(state){
		return {"id": "c1", "name": "Terms of use", "initiatorTenantId": "me", "state": state, "revision": 3,
			"isInternal": true, "personalAcceptanceRequired": true, "signedAt": state === "Draft" ? "" : "2027-01-01T00:00:00Z",
			"parties": [{"tenantId": "me", "tenantName": "Me", "state": "Signed"},
				{"tenantId": "audience:c1", "tenantName": "Users", "kind": "Audience", "state": "Signed"}],
			"links": [{"linkId": "l1", "tenantAId": "me", "tenantBId": "audience:c1", "isInForce": true}]}
	}

	function createPage(client, editorValues, pageValues){
		let editor = {"contractsApiClient": client, "tenantId": "t1", "contract": {"id": "c1", "personalAcceptanceRequired": false},
			"canViewMembers": true, "canEditAudience": true}
		for (let key in editorValues || {})
			editor[key] = editorValues[key]
		let values = {"editor": editor, "width": 900, "height": 600}
		for (let name in pageValues || {})
			values[name] = pageValues[name]
		// A page reads its list only while shown: the test case itself is not
		let page = createTemporaryObject(pageComp, testCase.parent, values)
		verify(page)
		return page
	}

	function users(count, firstNumber){
		let result = []
		for (let i = 0; i < count; i++)
			result.push({"userId": "u" + (firstNumber + i), "userName": "User " + (firstNumber + i), "source": "Manual", "state": "Pending"})
		return result
	}

	// --- The party of the list ---

	function test_aListOfUsersMakesAnInternalContract(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let view = createView(client, "")

		verify(!view.isInternal)
		view.addAudienceParty()
		verify(view.isInternal)
		verify(view.hasAudience)
		verify(!view.hasPartners, "A contract with people has no partners")
		compare(view.parties.length, 2)
		compare(view.links.length, 0, "The server links the organization with its list")
		view.addAudienceParty()
		compare(view.parties.length, 2, "A contract has one list")

		let draft = view.__buildDraft()
		compare(draft.parties[0].kind, "Organization")
		compare(draft.parties[1].kind, "Audience")

		// Groups and a list go together; the groups chosen keep the list
		view.setGroupParties(["g1"], {"g1": "Sales"})
		compare(view.parties.length, 3)
		view.setGroupParties([], {})
		verify(view.hasAudience)

		view.removeParty(view.parties[1].tenantId)
		verify(!view.isInternal)
		verify(!view.hasAudience)
	}

	// The stored list has its own page; the users of the groups have theirs only with groups
	function test_theStoredListHasItsPage(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let view = createView(client, "c1")
		tryCompare(client, "contractReads", 1)
		client.contract = testCase.storedContract("Active")
		client.deliverContract()

		let pages = findChild(view, "contractPages")
		verify(pages !== null)
		verify(pages.getIndexById("Audience") >= 0, "The list is shown")
		compare(pages.getIndexById("Members"), -1, "No group, no users of the groups")
		verify(view.canEditAudience, "The list changes after the conclusion too")
		verify(!view.isEditable, "The terms of the signed contract do not change")

		// The organization without the right to see the groups sees no list
		view.stateManager.canViewOrganizationGroups = false
		tryVerify(function(){ return pages.getIndexById("Audience") < 0 })
	}

	function test_anEndedContractKeepsItsList(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let view = createView(client, "c1")
		tryCompare(client, "contractReads", 1)
		client.contract = testCase.storedContract("Terminated")
		client.deliverContract()
		verify(!view.canEditAudience, "The list of an ended contract does not change")
		verify(findChild(view, "contractPages").getIndexById("Audience") >= 0, "It is still shown")
	}

	function test_theListChangesWithTheRightToEdit(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let view = createView(client, "c1")
		tryCompare(client, "contractReads", 1)
		client.contract = testCase.storedContract("Draft")
		client.deliverContract()
		verify(view.canEditAudience)
		view.stateManager.canEditContracts = false
		verify(!view.canEditAudience, "Without the right to edit the list does not change")
	}

	// --- The page of the list ---

	function test_theListIsReadAPageAtATime(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let page = createPage(client)
		page.updateGui()
		wait(0)
		compare(client.audienceRequests.length, 1)
		compare(client.audienceRequests[0].query, ["t1", "c1"])
		compare(client.audienceRequests[0].request, {"text": "", "state": "", "offset": 0, "count": 50})

		client.audienceRequests[0].callback({"users": testCase.users(50, 1), "totalCount": 120, "audienceCount": 120,
			"acceptedCount": 7, "declinedCount": 2}, "")
		compare(page.userRows.length, 50)
		compare(page.userRows[0].user, "User 1")
		compare(page.userRows[0].acceptance, "Signed automatically (as the contract)")
		compare(page.userRows[0].state, "Not needed", "The contract is accepted for the user")
		compare(page.__audienceCount, 120)
		compare(page.__acceptedCount, 7)

		// The search and the answer start from the first page; the next page goes on from the offset
		page.__offset = 50
		page.setFilter("ann", "Declined")
		compare(client.audienceRequests[1].request, {"text": "ann", "state": "Declined", "offset": 0, "count": 50})
		client.audienceRequests[1].callback({"users": [{"userId": "u9", "userName": "Anna", "state": "Declined", "acceptanceRequired": true,
			"comment": "Not my contract"}], "totalCount": 1, "audienceCount": 120, "acceptedCount": 7, "declinedCount": 2}, "")
		compare(page.userRows.length, 1)
		compare(page.userRows[0].acceptance, "Must accept")
		compare(page.userRows[0].comment, "Not my contract", "The organization sees why the user refused")
		page.setFilter("ann", "Declined")
		compare(client.audienceRequests.length, 2, "The same filter reads nothing again")
	}

	function test_whoDidNotAnswerIsReminded(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let commands = []
		let page = createPage(client, {"isConcluded": true, "isBusy": false, "run": function(command){ commands.push(command) }})
		let button = findChild(page, "ContractAudienceRemind")
		page.updateGui()
		wait(0)
		verify(!button.visible, "Nobody is on the list yet")
		client.audienceRequests[0].callback({"users": testCase.users(3, 1), "totalCount": 3, "audienceCount": 3,
			"acceptedCount": 1, "declinedCount": 1}, "")
		verify(button.visible)
		button.clicked()
		compare(commands, ["RemindContractMembers"])

		page.setFilter("", "Accepted")
		client.audienceRequests[1].callback({"users": testCase.users(2, 1), "totalCount": 2, "audienceCount": 3,
			"acceptedCount": 2, "declinedCount": 1}, "")
		verify(!button.visible, "Everybody answered")
	}

	// The editor asks for the list as it loads the page, which is shown in the same step: one read
	function test_aPageLoadedAndShownReadsOnce(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let page = createPage(client, {}, {"visible": false})
		page.updateGui()
		page.visible = true
		wait(0)
		compare(client.audienceRequests.length, 1)
		client.audienceRequests[0].callback({"users": testCase.users(1, 1), "totalCount": 1, "audienceCount": 1,
			"acceptedCount": 0, "declinedCount": 0}, "")
		wait(0)
		compare(client.audienceRequests.length, 1, "The list is not read again after its answer")
	}

	// An answer of a user of the list, told by a notification, is read at once; other notifications change nothing
	function test_anAnswerToldByANotificationIsReadAtOnce(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let page = createPage(client, {}, {})
		wait(0)
		compare(client.audienceRequests.length, 1)
		client.audienceRequests[0].callback({"users": testCase.users(1, 1), "totalCount": 1, "audienceCount": 1,
			"acceptedCount": 0, "declinedCount": 0}, "")
		wait(0)

		Events.sendEvent("NotificationsReceived", [{"typeId": "imtauth.ContractTermsAccepted", "subjectTypeId": "TenantContract", "subjectId": "c2"},
			{"typeId": "imtauth.ContractTermsOffered", "subjectTypeId": "UserContract", "subjectId": "c1"}])
		wait(0)
		compare(client.audienceRequests.length, 1, "Another contract and another type are not read")

		Events.sendEvent("NotificationsReceived", [{"typeId": "imtauth.ContractTermsRefused", "subjectTypeId": "TenantContract", "subjectId": "c1"},
			{"typeId": "imtauth.ContractTermsAccepted", "subjectTypeId": "TenantContract", "subjectId": "c1"}])
		wait(0)
		compare(client.audienceRequests.length, 2, "The answers of the contract give one read")
	}

	// An empty list tells how to fill it, a search without a match says so
	function test_anEmptyListSaysWhatToDo(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let page = createPage(client)
		page.updateGui()
		wait(0)
		client.audienceRequests[0].callback({"users": [], "totalCount": 0, "audienceCount": 0, "acceptedCount": 0, "declinedCount": 0}, "")
		let empty = findChild(page, "ContractAudienceEmpty")
		verify(empty.text.indexOf("The list is empty. Add users") === 0, empty.text)

		page.setFilter("zz", "")
		client.audienceRequests[1].callback({"users": [], "totalCount": 0, "audienceCount": 3, "acceptedCount": 0, "declinedCount": 0}, "")
		compare(empty.text, "No user of the list matches")

		let readOnly = createPage(client, {"canEditAudience": false})
		compare(findChild(readOnly, "ContractAudienceEmpty").text, "The list is empty")
	}

	function test_aPagePastTheEndReadsTheLastOne(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let page = createPage(client)
		page.__offset = 100
		page.updateGui()
		wait(0)
		client.audienceRequests[0].callback({"users": [], "totalCount": 60, "audienceCount": 60, "acceptedCount": 0, "declinedCount": 0}, "")
		compare(client.audienceRequests.length, 2)
		compare(client.audienceRequests[1].request.offset, 50)
	}

	function test_anAnswerOfAnotherContractIsDropped(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let page = createPage(client)
		page.updateGui()
		wait(0)
		page.editor = {"contractsApiClient": client, "tenantId": "t1", "contract": {"id": "c2"}, "canViewMembers": true, "canEditAudience": true}
		client.audienceRequests[0].callback({"users": testCase.users(3, 1), "totalCount": 3, "audienceCount": 3, "acceptedCount": 0, "declinedCount": 0}, "")
		compare(page.userRows.length, 0, "The list of the contract before is not shown")
	}

	function test_theListChangesOneAtATime(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let page = createPage(client)
		page.updateGui()
		wait(0)
		client.audienceRequests[0].callback({"users": testCase.users(2, 1), "totalCount": 2, "audienceCount": 2, "acceptedCount": 0, "declinedCount": 0}, "")

		page.acceptanceChoice = 1
		page.addUsers(["u5", "u6"])
		compare(client.changes.length, 1)
		compare(client.changes[0].change, {"userIds": ["u5", "u6"], "acceptanceRequired": 1})
		// Another change waits for the answer of the first
		page.removeUser("u1")
		page.addAllCreatedUsers()
		compare(client.changes.length, 1)

		client.changes[0].callback({"addedCount": 2, "alreadyCount": 0, "removedCount": 0, "notFound": []}, "")
		compare(client.audienceRequests.length, 2, "The list is read again")

		page.acceptanceChoice = -1
		page.addAllCreatedUsers()
		compare(client.changes[1].change, {"allCreatedUsers": true, "acceptanceRequired": -1})
		client.changes[1].callback(null, "No right")
		compare(client.audienceRequests.length, 2, "A failed change reads nothing")

		page.importUsers("  ")
		compare(client.changes.length, 2, "No text, no import")
		page.importUsers("anna@example.com\nboris")
		compare(client.changes[2].text, "anna@example.com\nboris")
		compare(client.changes[2].acceptanceRequired, -1)
		client.changes[2].callback({"addedCount": 1, "alreadyCount": 0, "removedCount": 0, "notFound": ["boris"]}, "")

		page.removeUser("u1")
		compare(client.changes[3].userIds, ["u1"])
	}

	// The dialog of an import with the text typed into it
	function openImport(page, text){
		ModalDialogManager.openDialog(page.__importDialogComp, {})
		tryVerify(function(){ return ModalDialogManager.topItem !== null && ModalDialogManager.topItem.contentItem !== null
			&& ModalDialogManager.topItem.buttonsModel.count > 0 }, 3000)
		let dialog = ModalDialogManager.topItem
		dialog.contentItem.setText(text)
		return dialog
	}

	// The found users are added, the names not found stay in the field with the reason until they are corrected
	function test_theNamesNotFoundStayInTheImport(){
		testCase.useDialogs()
		let client = createTemporaryObject(contractsClientComp, testCase)
		let page = createPage(client)
		wait(0)
		let reads = client.audienceRequests.length
		let dialog = openImport(page, "anna@example.com\nboris\nvera")
		let note = findChild(dialog, "ContractAudienceImportNote")
		verify(!note.visible)

		dialog.finished(Enums.ok)
		compare(client.changes.length, 1)
		verify(!dialog.buttonIsEnabled(Enums.ok), "The answer is waited for")
		dialog.finished(Enums.ok)
		compare(client.changes.length, 1, "Nothing is sent twice")

		client.changes[0].callback({"addedCount": 1, "alreadyCount": 0, "removedCount": 0, "notFound": ["boris", "vera"]}, "")
		compare(ModalDialogManager.count, 1, "The dialog stays")
		compare(dialog.contentItem.text, "boris\nvera", "Only the names not found are left")
		verify(note.visible)
		verify(note.text.indexOf("Users added to the list: 1; not found: 2") === 0, note.text)
		verify(dialog.buttonIsEnabled(Enums.ok))

		// A refused import keeps the text
		dialog.contentItem.setText("boris@example.com")
		dialog.finished(Enums.ok)
		client.changes[1].callback(null, "No right")
		compare(note.text, "No right")
		compare(dialog.contentItem.text, "boris@example.com")

		dialog.finished(Enums.ok)
		client.changes[2].callback({"addedCount": 1, "alreadyCount": 0, "removedCount": 0, "notFound": []}, "")
		tryCompare(ModalDialogManager, "count", 0, 3000, "Every name was found")
	}

	// The names typed for one contract are never sent to another, and its change does not wait for the answer of the first
	function test_theImportClosesWithItsContract(){
		testCase.useDialogs()
		let client = createTemporaryObject(contractsClientComp, testCase)
		let page = createPage(client)
		let dialog = openImport(page, "boris")
		dialog.finished(Enums.ok)
		compare(client.changes.length, 1)

		page.editor = {"contractsApiClient": client, "tenantId": "t2", "contract": {"id": "c2"}, "canViewMembers": true, "canEditAudience": true}
		tryCompare(ModalDialogManager, "count", 0, 3000)
		client.changes[0].callback({"addedCount": 0, "alreadyCount": 0, "removedCount": 0, "notFound": ["boris"]}, "")
		page.removeUser("u1")
		compare(client.changes.length, 2)
	}

	// A user who answered loses the permissions with the removal: it is confirmed first, and the answer is asked again
	function test_aUserWhoAnsweredIsRemovedAfterAConfirmation(){
		testCase.useDialogs()
		let client = createTemporaryObject(contractsClientComp, testCase)
		let page = createPage(client)

		page.requestRemoveUser("u1", "Anna", "Pending")
		compare(client.changes.length, 1, "A user who did not answer is removed at once")
		compare(ModalDialogManager.count, 0)
		client.changes[0].callback({"addedCount": 0, "alreadyCount": 0, "removedCount": 1, "notFound": []}, "")

		page.requestRemoveUser("u2", "Anna", "Accepted")
		compare(client.changes.length, 1, "The removal waits for the confirmation")
		tryCompare(ModalDialogManager, "count", 1)
		let dialog = ModalDialogManager.topItem
		verify(dialog.message.indexOf("Anna accepted the contract") === 0, dialog.message)
		verify(dialog.message.indexOf("suspended") > 0, dialog.message)
		dialog.finished(Enums.no)
		compare(client.changes.length, 1, "Not confirmed, not removed")

		ModalDialogManager.closeDialog()
		page.requestRemoveUser("u3", "Boris", "Declined")
		tryCompare(ModalDialogManager, "count", 1)
		dialog = ModalDialogManager.topItem
		verify(dialog.message.indexOf("Boris refused the contract") === 0, dialog.message)
		dialog.finished(Enums.yes)
		compare(client.changes.length, 2)
		compare(client.changes[1].userIds, ["u3"])
	}

	function test_aUserWithoutTheRightChangesNothing(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let page = createPage(client, {"canEditAudience": false})
		page.addUsers(["u5"])
		page.addAllCreatedUsers()
		page.importUsers("anna")
		page.removeUser("u1")
		compare(client.changes.length, 0)
		verify(!findChild(page, "ContractAudienceAdd").visible)
	}

	Component {
		id: stateBarComp

		ContractStateBar {
			width: 900
		}
	}

	// The list receives the permissions: its chip says so, not that the list signed
	function test_theChipOfTheListNamesTheRecipients(){
		let bar = createTemporaryObject(stateBarComp, testCase, {"contractState": "Active", "ownTenantId": "org", "parties": [
			{"tenantId": "org", "tenantName": "Org", "kind": "Organization", "state": "Signed"},
			{"tenantId": "audience", "tenantName": "Users", "kind": "Audience", "state": "Signed"},
			{"tenantId": "g1", "tenantName": "Sales", "kind": "Group", "state": "Signed"}]})
		verify(bar)
		compare(findChild(bar, "ContractPartyChip_org").text, "Org (you): Signed")
		compare(findChild(bar, "ContractPartyChip_audience").text, "Users: Recipient list")
		compare(findChild(bar, "ContractPartyChip_g1").text, "Sales: Recipient group")
	}

	function test_theTextsOfTheChange(){
		compare(ContractTexts.audienceChangeText({"addedCount": 2, "alreadyCount": 1, "removedCount": 0, "notFound": ["x"]}),
				"Users added to the list: 2; already in the list: 1; not found: x")
		compare(ContractTexts.audienceChangeText({"addedCount": 0, "alreadyCount": 0, "removedCount": 3, "notFound": []}),
				"Users removed from the list: 3")
		compare(ContractTexts.audienceChangeText({"addedCount": 0, "alreadyCount": 0, "removedCount": 0, "notFound": []}), "Nothing changed")
		// Tens of thousands of names are counted, not listed
		compare(ContractTexts.importRemainderText({"addedCount": 2, "alreadyCount": 1, "removedCount": 0, "notFound": ["x", "y"]}),
				"Users added to the list: 2; already in the list: 1; not found: 2. The names not found are left in the field: correct or remove them.")
		compare(ContractTexts.eventText("AudienceAdded"), "Users added to the list")
		compare(ContractTexts.audienceSourceText("CreatedUsers"), "Created users")
	}

	function test_theComponentsCompile_data(){
		return [{"tag": "ContractAudiencePage"}, {"tag": "ContractAudienceCandidateDataProvider"}, {"tag": "ContractPartiesPage"}]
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

	// No answer state is every answer: an empty state would be refused by the server
	function test_theListRequestSendsTheStateOnlyWhenChosen(){
		let client = testCase.createGqlClient()
		GqlTestTransport.responseBody = '{"data":{"GetContractAudience":{"users":[{"userId":"u1","userName":"Anna","state":"Accepted"}],"totalCount":1,"audienceCount":5,"acceptedCount":1,"declinedCount":0}}}'

		let answer = null
		client.fetchContractAudience("me", "c1", {"text": "an", "state": "", "offset": 50, "count": 50}, function(data, errorText){
			answer = {"data": data, "errorText": errorText}
		})
		tryVerify(function(){ return answer !== null })
		let request = GqlTestTransport.parseLastRequest()
		verify(request.parsed, "server-side parser rejected: " + GqlTestTransport.lastRequestBody)
		compare(request.commandId, "GetContractAudience")
		compare(request.params.input.text, "an")
		compare(request.params.input.offset, 50)
		verify(!/state/.test(JSON.parse(GqlTestTransport.lastRequestBody).query))
		compare(answer.data.audienceCount, 5)
		compare(answer.data.users[0].userName, "Anna")

		client.fetchContractAudience("me", "c1", {"text": "", "state": "Declined", "offset": 0, "count": 50}, function(data, errorText){})
		request = GqlTestTransport.parseLastRequest()
		verify(request.parsed, "server-side parser rejected: " + GqlTestTransport.lastRequestBody)
		compare(request.params.input.state, "Declined")
	}

	// The acceptance goes only when the users get their own: absent, they follow the contract
	function test_theChangesSendTheAcceptanceOnlyWhenChosen(){
		let client = testCase.createGqlClient()
		GqlTestTransport.responseBody = '{"data":{"AddContractAudience":{"success":true,"addedCount":2,"alreadyCount":1,"notFound":["x"]}}}'

		let answer = null
		client.addContractAudience("me", "c1", {"userIds": ["u1", "u2"], "acceptanceRequired": -1}, function(data, errorText){
			answer = {"data": data, "errorText": errorText}
		})
		tryVerify(function(){ return answer !== null })
		let request = GqlTestTransport.parseLastRequest()
		verify(request.parsed, "server-side parser rejected: " + GqlTestTransport.lastRequestBody)
		compare(request.commandId, "AddContractAudience")
		compare(request.params.input.userIds, ["u1", "u2"])
		let query = JSON.parse(GqlTestTransport.lastRequestBody).query
		verify(!/acceptanceRequired|allCreatedUsers/.test(query), query)
		compare(answer.data, {"addedCount": 2, "alreadyCount": 1, "removedCount": 0, "notFound": ["x"]})

		client.addContractAudience("me", "c1", {"allCreatedUsers": true, "acceptanceRequired": 0}, function(data, errorText){})
		request = GqlTestTransport.parseLastRequest()
		verify(request.parsed, "server-side parser rejected: " + GqlTestTransport.lastRequestBody)
		compare(request.params.input.allCreatedUsers, true)
		compare(request.params.input.acceptanceRequired, false)
		verify(!/userIds/.test(JSON.parse(GqlTestTransport.lastRequestBody).query))

		GqlTestTransport.responseBody = '{"data":{"ImportContractAudience":{"success":true,"addedCount":1}}}'
		client.importContractAudience("me", "c1", "anna@example.com\nboris", 1, function(data, errorText){})
		request = GqlTestTransport.parseLastRequest()
		verify(request.parsed, "server-side parser rejected: " + GqlTestTransport.lastRequestBody)
		compare(request.commandId, "ImportContractAudience")
		compare(request.params.input.text, "anna@example.com\nboris")
		compare(request.params.input.acceptanceRequired, true)

		// A refusal of the server is an error, not an empty change
		GqlTestTransport.responseBody = '{"data":{"RemoveContractAudience":{"success":false,"errorMessage":"The contract is over: its users no longer change"}}}'
		let failure = null
		client.removeContractAudience("me", "c1", ["u1"], function(data, errorText){
			failure = {"data": data, "errorText": errorText}
		})
		tryVerify(function(){ return failure !== null })
		request = GqlTestTransport.parseLastRequest()
		verify(request.parsed, "server-side parser rejected: " + GqlTestTransport.lastRequestBody)
		compare(request.params.input.userIds, ["u1"])
		compare(failure.data, null)
		compare(failure.errorText, "The contract is over: its users no longer change")
	}

	Component {
		id: candidatesProviderComp

		ContractAudienceCandidateDataProvider {}
	}

	// The users to add are ticked one after another and added together
	function test_severalCandidatesAreTicked(){
		let provider = createTemporaryObject(candidatesProviderComp, testCase)
		verify(provider.multiSelect, "A pick keeps the list open")
		provider.toggleItem("u1", {"id": "u1", "title": "Anna"})
		provider.toggleItem("u2", {"id": "u2", "title": "Kira"})
		compare(provider.getSelectedIds().sort(), ["u1", "u2"])
		provider.toggleItem("u1", {"id": "u1", "title": "Anna"})
		compare(provider.getSelectedIds(), ["u2"], "A second tick takes the user away")
	}

	// A user who is no member is connected to the organization: created by it, or connected by an invitation or a code
	function test_aCandidateWhoIsNoMemberIsShownAsConnected(){
		let client = {
			fetchContractAudienceCandidates: function(tenantId, contractId, request, callback){
				callback({"candidates": [{"userId": "u1", "userName": "Anna", "isMember": true},
					{"userId": "u2", "userName": "Kira", "isMember": false}], "totalCount": 2}, "")
			}
		}
		let provider = createTemporaryObject(candidatesProviderComp, testCase, {"contractsApiClient": client, "tenantId": "me", "contractId": "c1"})
		provider.fetch("")
		tryCompare(provider.items, "length", 2)
		compare(provider.items[0].title, "Anna")
		compare(provider.items[1].title, "Kira (connected user)")
		compare(provider.items[1].isMember, false)
	}

	function test_theCandidatesAreSearchedOnTheServer(){
		let client = testCase.createGqlClient()
		GqlTestTransport.responseBody = '{"data":{"GetContractAudienceCandidates":{"candidates":[{"userId":"u3","userName":"Kira","isMember":false}],"totalCount":31}}}'

		let answer = null
		client.fetchContractAudienceCandidates("me", "c1", {"text": "ki", "offset": 20, "count": 20}, function(data, errorText){
			answer = data
		})
		tryVerify(function(){ return answer !== null })
		let request = GqlTestTransport.parseLastRequest()
		verify(request.parsed, "server-side parser rejected: " + GqlTestTransport.lastRequestBody)
		compare(request.commandId, "GetContractAudienceCandidates")
		compare(request.params.input.text, "ki")
		compare(request.params.input.offset, 20)
		compare(answer.totalCount, 31)
		compare(answer.candidates[0].isMember, false)
	}
}
