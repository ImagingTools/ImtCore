import QtQuick 2.12
import QtTest 1.12
import imtauthgui 1.0
import imtqmltest 1.0

TestCase {
	id: testCase

	name: "ContractView"
	when: windowShown

	// Records what the card sends; the answers are given by the test
	Component {
		id: contractsClientComp

		QtObject {
			property var contracts: []
			property var contract: null
			property var privateInfo: null
			property var events: []
			property var partyCandidates: []
			property var partyRoles: [{"roleId": "supplier", "name": "Supplier", "isPartyRole": true, "isLinkRole": true},
				{"roleId": "customer", "name": "Customer", "isPartyRole": true, "isLinkRole": true}]
			property var contractTypes: [{"typeId": "star", "name": "Star", "linkScheme": "Star", "starRoleId": "supplier"}]
			property Component contractCommandsControllerComp: null
			property var lastDraft: null
			property string lastCommand: ""
			property int lastRevision: -1
			property int contractReads: 0
			property int eventReads: 0
			property var privateWrites: []

			signal contractsReceived()
			signal contractReceived(string contractId)
			signal eventsReceived(string contractId)
			signal partyCandidatesReceived()
			signal commandSucceeded(string command, string contractId, int revision)
			signal commandFailed(string command, string errorMessage)
			signal attachmentReceived(string attachmentId, string fileName, string mimeType, string data)
			signal contractNotified(string contractId, string tenantId, string sourceUserId, string sourceUserName)
			signal partyRolesReceived()
			signal contractTypesReceived()

			function fetchPartyRoles(tenantId, includeArchived){}
			function fetchContractTypes(tenantId, includeArchived){}
			function fetchPartyCandidates(tenantId){}
			function fetchContract(tenantId, contractId){ contractReads++ }
			function fetchEvents(tenantId, contractId){ eventReads++ }
			function setPrivateInfo(tenantId, contractId, info){ privateWrites.push(info) }
			function createContract(tenantId, draft){ lastCommand = "CreateContract"; lastDraft = draft }
			function updateContract(tenantId, contractId, revision, draft){ lastCommand = "UpdateContract"; lastDraft = draft; lastRevision = revision }
			function runCommand(command, tenantId, contractId, revision, comment){ lastCommand = command }
		}
	}

	Component {
		id: stateManagerComp

		QtObject {
			property bool canEditContracts: true
			property bool canApproveContracts: true
			property bool canSignContracts: true
			property bool canGiveContractPermissions: true
			property bool canDistributeContractPermissions: true
			property var pendingMembers: []
		}
	}

	Component {
		id: viewComp

		ContractView {
			width: 900
			height: 700
		}
	}

	function init(){
		failOnWarning(/ReferenceError|TypeError/)
	}

	function createView(client, contractId){
		let view = createTemporaryObject(viewComp, testCase.parent, {"tenantId": "me", "tenantName": "Me", "contractId": contractId,
			"contractsApiClient": client, "stateManager": createTemporaryObject(stateManagerComp, testCase)})
		verify(view !== null, "The card is created")
		// The dialog starts the card once its parameters are set
		view.start()
		return view
	}

	// A new draft has the organization as its party, and every added party is linked with every other one
	function test_aNewDraftLinksEveryPair(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let view = createView(client, "")

		verify(view.isNew)
		verify(view.isEditable)
		compare(view.parties.length, 1)
		compare(view.parties[0].tenantId, "me")

		view.addParty("a", "A", "customer", "Customer")
		view.addParty("b", "B", "", "")
		compare(view.links.length, 3, "Three parties have three pairs")

		view.removeParty("b")
		compare(view.links.length, 1)
		compare(view.links[0].tenantBId, "a")
	}

	// A type with a star links its center with every other party only
	function test_aStarTypeLinksTheCenter(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let view = createView(client, "")

		view.addParty("a", "A", "supplier", "Supplier")
		view.addParty("b", "B", "customer", "Customer")
		view.applyType("star")

		compare(view.links.length, 2)
		for (let i = 0; i < view.links.length; i++)
			verify(view.links[i].tenantAId === "a" || view.links[i].tenantBId === "a", "Every link has the center")
	}

	// A pair keeps its saved link, so the permissions given within it stay
	function test_aSavedLinkIsKept(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let view = createView(client, "")

		view.addParty("a", "A", "", "")
		view.links = [{"linkId": "link-1", "tenantAId": "me", "tenantBId": "a", "isMessagingAllowed": false, "isSharingAllowed": true}]
		view.addParty("b", "B", "", "")

		let kept = view.__findLink("me", "a")
		compare(kept.linkId, "link-1")
		compare(kept.isMessagingAllowed, false)
	}

	// The draft sent has the parties with their roles and nothing the API does not take
	function test_saveSendsTheDraft(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let view = createView(client, "")

		view.addParty("a", "A", "customer", "Customer")
		view.save()
		compare(client.lastCommand, "", "A contract without a name is not sent")

		let draft = view.__buildDraft()
		compare(draft.parties.length, 2)
		compare(draft.parties[1].roleId, "customer")
		compare(Object.keys(draft.parties[1]).sort(), ["roleId", "tenantId"])
		compare(draft.links.length, 1)
		verify(!("signOrder" in draft) && !("signDeadline" in draft), "The draft has no signing order and no deadline")
	}

	// A party other than the initiator reads the terms; its steps follow its state
	function test_anInvitedPartyDoesNotEditTheTerms(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let view = createView(client, "c1")
		tryCompare(client, "contractReads", 1)

		client.contract = {"id": "c1", "name": "Supply", "initiatorTenantId": "other", "state": "Negotiation", "revision": 3,
			"submittedAt": "2027-01-01T00:00:00Z",
			"parties": [{"tenantId": "other", "tenantName": "Other", "state": "Reviewing"},
				{"tenantId": "me", "tenantName": "Me", "state": "Reviewing"}],
			"links": [{"linkId": "l1", "tenantAId": "other", "tenantBId": "me", "isInForce": false}]}
		client.contractReceived("c1")

		verify(!view.isNew)
		verify(!view.isInitiator)
		verify(!view.isEditable)
		verify(view.isNegotiated)
		compare(view.myPartyState, "Reviewing")
		compare(view.links.length, 1)

		view.run("ApproveContract", "")
		compare(client.lastCommand, "ApproveContract")
	}

	// A party is offered the templates of its roles towards the organization only: its role in the link, then in the contract
	function test_thePartnersCarryTheirRoles(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let view = createView(client, "c1")
		tryCompare(client, "contractReads", 1)

		client.contract = {"id": "c1", "name": "Supply", "initiatorTenantId": "me", "state": "Negotiation", "revision": 1,
			"submittedAt": "2027-01-01T00:00:00Z",
			"parties": [{"tenantId": "me", "tenantName": "Me", "state": "Reviewing", "roleId": "supplier"},
				{"tenantId": "a", "tenantName": "A", "state": "Reviewing", "roleId": "partner"},
				{"tenantId": "b", "tenantName": "B", "state": "Reviewing", "roleId": "customer"}],
			"links": [{"linkId": "l1", "tenantAId": "me", "tenantBId": "a", "roleAId": "supplier", "roleBId": "partner"},
				{"linkId": "l2", "tenantAId": "b", "tenantBId": "me", "roleAId": "subscriber", "roleBId": "supplier"}]}
		client.contractReceived("c1")

		let partners = view.linkedPartners()
		compare(partners.length, 2)
		compare(partners[0].tenantId, "a")
		compare(partners[0].roleIds, ["partner"])
		compare(partners[1].tenantId, "b")
		compare(partners[1].roleIds, ["subscriber", "customer"])
	}

	// A contract of the organization, sent to one partner
	function editableContract(revision){
		return {"id": "c1", "name": "Supply", "initiatorTenantId": "me", "state": "Negotiation", "revision": revision,
			"submittedAt": "2027-01-01T00:00:00Z", "termDays": 365, "terminationNoticeDays": 30,
			"parties": [{"tenantId": "me", "tenantName": "Me", "state": "Reviewing"},
				{"tenantId": "a", "tenantName": "A", "state": "Reviewing"}],
			"links": [{"linkId": "l1", "tenantAId": "me", "tenantBId": "a"}]}
	}

	function loadEditable(client, revision){
		let view = createView(client, "c1")
		client.contract = testCase.editableContract(revision)
		client.contractReceived("c1")
		wait(50)
		tryCompare(client, "contractReads", 1)
		verify(view.isEditable)
		verify(!view.isDirty, "A loaded contract has no changes")
		return view
	}

	function test_aForeignProductContractIsReadOnly(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let view = createView(client, "c1")
		let contract = testCase.editableContract(1)
		contract.productId = "OtherProduct"
		contract.isReadOnly = true
		client.contract = contract
		client.contractReceived("c1")
		verify(!view.canEdit)
		verify(!view.canApprove)
		verify(!view.canSign)
		verify(!view.canGive)
		verify(!view.canDistribute)
		verify(!view.isEditable)
	}

	// The product column is for a list with contracts of other products only
	function test_theProductColumnShowsOnlyWithOtherProducts(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let component = Qt.createComponent("qrc:/qml/imtauthgui/TenantContractsPage.qml")
		compare(component.status, Component.Ready, component.errorString())
		let page = createTemporaryObject(component, testCase, {"contractsApiClient": client})
		verify(page !== null)

		client.contracts = [{"id": "c1", "productId": "ProLife", "name": "Own"}]
		client.contractsReceived()
		verify(!page.hasOtherProducts)
		compare(page.columnIds.indexOf("productId"), -1)
		compare(page.columnIds.length, page.columnNames.length)

		client.contracts = [{"id": "c1", "productId": "Puma", "name": "Own"}, {"id": "c2", "productId": "ProLife", "name": "Other", "isReadOnly": true}]
		client.contractsReceived()
		verify(page.hasOtherProducts)
		compare(page.columnIds.indexOf("productId"), 2)
		compare(page.columnNames[2], "Product")
		compare(page.columnIds.length, page.columnNames.length)
	}

	// The card knows its unsaved changes; a save sends the revision they are based on
	function test_anEditMakesTheCardDirty(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let view = testCase.loadEditable(client, 3)
		verify(!view.canSave, "Nothing to save")

		view.addParty("b", "B", "customer", "Customer")
		tryCompare(view, "isDirty", true)
		verify(view.canSave)

		view.save()
		compare(client.lastCommand, "UpdateContract")
		compare(client.lastRevision, 3)
	}

	// The others go on while the user edits: their steps show at once, the edits stay
	function test_aChangeOfTheOthersKeepsTheEdits(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let view = testCase.loadEditable(client, 3)
		view.addParty("b", "B", "customer", "Customer")
		tryCompare(view, "isDirty", true)

		client.contractNotified("c1", "me", "u2", "Ann")
		client.contractNotified("c1", "me", "u2", "Ann")
		client.contractNotified("c1", "me", "u2", "Ann")
		tryCompare(client, "contractReads", 2)
		compare(client.eventReads, 2)
		let approved = testCase.editableContract(3)
		approved.parties[1].state = "Approved"
		client.contract = approved
		client.contractReceived("c1")

		compare(view.contractParty("a").state, "Approved")
		compare(view.parties.length, 3, "The edits stay")
		verify(!view.hasConflict)
		verify(view.canSave)
	}

	function test_otherOrganizationsDoNotReloadTheCard(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		testCase.loadEditable(client, 3)

		client.contractNotified("c1", "other", "u2", "Ann")
		wait(100)
		compare(client.contractReads, 1)
		compare(client.eventReads, 1)
	}

	function test_assigningResponsibilitySendsOnlyTheUser(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		client.privateInfo = {"responsibleUserId": "", "internalNumber": "42", "notes": "Internal", "reminderDays": 5}
		let view = testCase.loadEditable(client, 3)

		view.setResponsibleUser("")
		compare(client.privateWrites.length, 0)
		view.setResponsibleUser("member")
		view.setResponsibleUser("member")
		compare(client.privateWrites.length, 1)
		compare(client.privateWrites[0], {"responsibleUserId": "member"})
	}

	// The terms changed under the edits: they cannot be saved until the contract is reloaded
	function test_aNewRevisionUnderTheEditsIsAConflict(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let view = testCase.loadEditable(client, 3)
		view.addParty("b", "B", "customer", "Customer")
		tryCompare(view, "isDirty", true)

		client.contract = testCase.editableContract(4)
		client.contractReceived("c1")
		verify(view.hasConflict)
		verify(!view.canSave)
		compare(view.parties.length, 3, "The edits are not dropped silently")

		view.discardChanges()
		compare(view.parties.length, 2)
		wait(50)
		verify(!view.isDirty)
		verify(!view.hasConflict)
	}

	// Without edits a change of the others replaces the copy at once
	function test_aChangeWithoutEditsIsShown(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let view = testCase.loadEditable(client, 3)

		let renamed = testCase.editableContract(4)
		renamed.name = "Supply 2"
		client.contract = renamed
		client.contractReceived("c1")
		compare(view.draft.name, "Supply 2")
		wait(50)
		verify(!view.isDirty)
	}

	// The answer of another card does not touch this one
	function test_anotherContractIsIgnored(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let view = createView(client, "c1")

		client.contract = {"id": "c2", "name": "Other", "initiatorTenantId": "me", "state": "Draft", "parties": []}
		client.contractReceived("c2")

		verify(view.contract === null)
	}

	function test_theComponentsCompile_data(){
		return [
			{"tag": "ContractPartyDialog"}, {"tag": "ContractReasonDialog"}, {"tag": "ContractSignDialog"},
			{"tag": "ContractAllocationDialog"}, {"tag": "PartyRoleContractsPage"}, {"tag": "PartyRoleTemplatePage"}, {"tag": "ContractReferenceDialog"}, {"tag": "ContractRoleSlotDialog"},
			{"tag": "PartnerInviteDialog"}, {"tag": "TenantContractsPage"}, {"tag": "ChoiceModel"},
			{"tag": "ContractTermsPage"}, {"tag": "ContractPeriodPage"}, {"tag": "ContractPartiesPage"},
			{"tag": "ContractLinksPage"}, {"tag": "ContractPermissionsPage"}, {"tag": "ContractReferencesPage"},
			{"tag": "ContractDocumentsPage"}, {"tag": "ContractJournalPage"}, {"tag": "ContractStateBar"},
			{"tag": "TenantPartyRolesPage"}, {"tag": "PartyRoleView"}, {"tag": "TenantContractTypesPage"},
			{"tag": "ContractTypeView"}, {"tag": "TenantDirectoryProfileSection"}, {"tag": "TenantConnectionCodePage"}, {"tag": "TenantPartnersPage"}, {"tag": "DirectoryProfileDialog"}, {"tag": "DirectoryProfileEditDialog"}, {"tag": "PartyRoleDialog"}, {"tag": "ContractTypeDialog"}, {"tag": "ContractDialog"}, {"tag": "TenantDirectorySearchPage"},
			{"tag": "ContractsApiClient"}
		]
	}

	function test_theComponentsCompile(data){
		let component = Qt.createComponent("qrc:/qml/imtauthgui/" + data.tag + ".qml")
		compare(component.status, Component.Ready, component.errorString())
	}

	function test_theGqlClientCompiles(){
		let component = Qt.createComponent("qrc:/qml/imtguigql/GqlBasedContractsApiClient.qml")
		compare(component.status, Component.Ready, component.errorString())
	}

	function test_privateInfoMutationSendsOnlySuppliedFields(){
		let component = Qt.createComponent("qrc:/qml/imtguigql/GqlBasedContractsApiClient.qml")
		compare(component.status, Component.Ready, component.errorString())
		let client = createTemporaryObject(component, testCase)
		verify(client !== null)
		GqlTestTransport.reset()
		GqlTestTransport.responseBody = '{"data":{"SetContractPrivateInfo":{"success":true,"contractId":"c1"}}}'

		client.setPrivateInfo("me", "c1", {"responsibleUserId": "member"})
		tryCompare(GqlTestTransport, "requestCount", 1)
		let query = JSON.parse(GqlTestTransport.lastRequestBody).query
		verify(/responsibleUserId:\s*"member"/.test(query), query)
		verify(!/internalNumber|notes|reminderDays/.test(query), query)

		client.setPrivateInfo("me", "c1", {"notes": "", "reminderDays": 0})
		tryCompare(GqlTestTransport, "requestCount", 2)
		query = JSON.parse(GqlTestTransport.lastRequestBody).query
		verify(/notes:\s*""/.test(query), query)
		verify(/reminderDays:\s*0/.test(query), query)
		verify(!/responsibleUserId|internalNumber/.test(query), query)
	}

	// The template of a role is sent instead of the permissions: the server gives the ones of the template
	function test_givePermissionsByTemplateSendsTheRole(){
		let component = Qt.createComponent("qrc:/qml/imtguigql/GqlBasedContractsApiClient.qml")
		let client = createTemporaryObject(component, testCase)
		GqlTestTransport.reset()
		GqlTestTransport.responseBody = '{"data":{"GiveContractPermissions":{"success":true,"contractId":"c1","revision":2}}}'

		client.givePermissions("me", "c1", "partner", ["/Product/View"], "", "", "subscriber")
		tryCompare(GqlTestTransport, "requestCount", 1)
		let query = JSON.parse(GqlTestTransport.lastRequestBody).query
		verify(/templateRoleId:\s*"subscriber"/.test(query), query)
		verify(!/\/Product\/View/.test(query), query)
	}

	function test_givePermissionsToManyAnswersWithTheResults(){
		let component = Qt.createComponent("qrc:/qml/imtguigql/GqlBasedContractsApiClient.qml")
		let client = createTemporaryObject(component, testCase)
		let answered = createTemporaryObject(givenSpyComp, testCase, {"target": client})
		GqlTestTransport.reset()
		GqlTestTransport.responseBody = '{"data":{"GiveContractPermissionsToMany":{"success":true,"results":['
			+ '{"contractId":"c1","granteeTenantId":"p1","allocationId":"a1","status":"Done"},'
			+ '{"contractId":"c2","granteeTenantId":"p2","status":"Failed","errorMessage":"Refused"}]}}}'

		client.givePermissionsToMany("me", "subscriber", [{"contractId": "c1", "granteeTenantId": "p1"}, {"contractId": "c2", "granteeTenantId": "p2"}])
		tryCompare(answered, "count", 1)
		let query = JSON.parse(GqlTestTransport.lastRequestBody).query
		verify(/GiveContractPermissionsToMany/.test(query), query)
		verify(/templateRoleId:\s*"subscriber"/.test(query), query)
		verify(/contractId:\s*"c2"/.test(query) && /granteeTenantId:\s*"p2"/.test(query), query)
		let results = answered.signalArguments[0][0]
		compare(results.length, 2)
		compare(results[1].status, "Failed")
		compare(results[1].errorMessage, "Refused")
	}

	// The organization gives only what it holds; the roles of others and roles without a template are no templates
	function test_scopeAndTemplatesOfTheOrganization(){
		let groups = [{"groupId": "g", "groupName": "G", "entries": [{"permissionId": "a", "displayName": "A"}, {"permissionId": "b", "displayName": "B"}]},
					  {"groupId": "h", "groupName": "H", "entries": [{"permissionId": "c", "displayName": "C"}]}]
		let scoped = ContractTexts.scopedPermissionGroups(groups, ["b"])
		compare(scoped.length, 1)
		compare(scoped[0].entries.length, 1)
		compare(scoped[0].entries[0].permissionId, "b")
		compare(ContractTexts.permissionNames(["b", "x"], groups), "B, x")

		let roles = [{"roleId": "own", "ownerTenantId": "me", "templatePermissionIds": ["a"]},
					 {"roleId": "empty", "ownerTenantId": "me", "templatePermissionIds": []},
					 {"roleId": "archived", "ownerTenantId": "me", "isArchived": true, "templatePermissionIds": ["a"]},
					 {"roleId": "other", "ownerTenantId": "them", "templatePermissionIds": ["a"]},
					 {"roleId": "system", "isSystem": true, "ownerTenantId": "", "templatePermissionIds": ["a"]}]
		// A system role comes with the template of the organization: it is one of its templates
		let templates = ContractTexts.templateRoles(roles, "me")
		compare(templates.length, 2)
		compare(templates[0].roleId, "own")
		compare(templates[1].roleId, "system")
	}

	// The page of the parties is filtered and paged on the server; giving to all found sends the filter, not the parties
	function test_allocationTargetsAreFilteredAndPaged(){
		let component = Qt.createComponent("qrc:/qml/imtguigql/GqlBasedContractsApiClient.qml")
		let client = createTemporaryObject(component, testCase)
		let received = createTemporaryObject(targetsSpyComp, testCase, {"target": client})
		GqlTestTransport.reset()
		GqlTestTransport.responseBody = '{"data":{"GetContractAllocationTargets":{"totalCount":120,"notGivenCount":80,"targets":[{"contractId":"c1","granteeTenantId":"p1","isGiven":false}]}}}'

		client.fetchAllocationTargets("me", "subscriber", {"text": "Acme", "onlyNotGiven": true}, 50, 25)
		tryCompare(received, "count", 1)
		let query = JSON.parse(GqlTestTransport.lastRequestBody).query
		verify(/offset:\s*50/.test(query) && /count:\s*25/.test(query), query)
		verify(/text:\s*"Acme"/.test(query) && /onlyNotGiven:\s*true/.test(query), query)
		compare(client.allocationTargetsTotalCount, 120)
		compare(client.allocationTargetsNotGivenCount, 80)
		compare(client.allocationTargets.length, 1)

		GqlTestTransport.responseBody = '{"data":{"GiveContractPermissionsToMany":{"success":true,"results":[]}}}'
		client.givePermissionsToAllMatching("me", "subscriber", {"text": "Acme", "onlyNotGiven": false})
		tryCompare(GqlTestTransport, "requestCount", 2)
		query = JSON.parse(GqlTestTransport.lastRequestBody).query
		verify(/allMatching:\s*true/.test(query) && /text:\s*"Acme"/.test(query), query)
		verify(!/granteeTenantId/.test(query), query)
	}

	// The template gives roles of the organization: they are read for the editor and sent with the role, not its permissions
	function test_theTemplateGivesRolesOfTheOrganization(){
		let component = Qt.createComponent("qrc:/qml/imtguigql/GqlBasedContractsApiClient.qml")
		let client = createTemporaryObject(component, testCase)
		let received = createTemporaryObject(grantableSpyComp, testCase, {"target": client})
		GqlTestTransport.reset()
		GqlTestTransport.responseBody = '{"data":{"GetPartyRoleGrantableRoles":{"roles":[{"roleId":"operator","name":"Operator","permissionIds":["a","b"],"excludedPermissionIds":["admin"]}]}}}'

		client.fetchGrantableRoles("me")
		tryCompare(received, "count", 1)
		let query = JSON.parse(GqlTestTransport.lastRequestBody).query
		verify(/GetPartyRoleGrantableRoles/.test(query) && /tenantId:\s*"me"/.test(query), query)
		compare(client.grantableRoles.length, 1)
		compare(client.grantableRoles[0].excludedPermissionIds, ["admin"])

		GqlTestTransport.responseBody = '{"data":{"SavePartyRole":{"success":true,"itemId":"subscriber"}}}'
		client.savePartyRole("me", {"roleId": "subscriber", "name": "Subscriber", "grantedRoleIds": ["operator"], "isTemplateAutoGiven": true})
		tryCompare(GqlTestTransport, "requestCount", 2)
		query = JSON.parse(GqlTestTransport.lastRequestBody).query
		verify(/grantedRoleIds:\s*\["operator"\]/.test(query), query)
		verify(!/templatePermissionIds/.test(query), query)
	}

	// A refused reading of the roles is reported as such, so that the page waiting for them stops loading
	function test_aRefusedReadingOfTheRolesIsReported(){
		let component = Qt.createComponent("qrc:/qml/imtguigql/GqlBasedContractsApiClient.qml")
		let client = createTemporaryObject(component, testCase)
		let failed = createTemporaryObject(grantableFailedSpyComp, testCase, {"target": client})
		GqlTestTransport.reset()
		GqlTestTransport.responseBody = '{"data":{"GetPartyRoleGrantableRoles":{"errorMessage":"No access"}}}'

		client.fetchGrantableRoles("me")
		tryCompare(failed, "count", 1)
		compare(failed.signalArguments[0][0], "No access")
	}

	// The page reads the roles by itself, once; a failure ends the loading with the message and a retry reads again
	function test_theTemplatePageReadsTheRolesItself(){
		let client = createTemporaryObject(grantableClientComp, testCase)
		let form = createTemporaryObject(roleFormComp, testCase, {"contractsApiClient": client, "tenantId": "me"})
		let page = createTemporaryObject(templatePageComp, testCase, {"roleView": form})
		compare(client.requestedTenantIds, ["me"])
		verify(page.__isLoading)

		client.grantableRolesFailed("")
		verify(!page.__isLoading)
		verify(page.__errorText !== "", "A failure without a message is shown too")

		page.__isRequested = false
		page.__requestRoles()
		compare(client.requestedTenantIds, ["me", "me"])
		verify(page.__isLoading)
		compare(page.__errorText, "")
		client.grantableRolesReceived()
		verify(!page.__isLoading)
	}

	// The template of a system role is the own one of the organization: it is chosen and given, the rest stays as it is
	function test_aSystemRoleGivesTheRolesOfTheOrganization(){
		let client = createTemporaryObject(grantableClientComp, testCase)
		let system = {"roleId": "Partner", "name": "Partner", "isSystem": true, "ownerTenantId": "", "grantedRoleIds": ["operator"], "isPartyRole": true, "isLinkRole": true}
		let view = createTemporaryObject(partyRoleViewComp, testCase, {"contractsApiClient": client, "tenantId": "me", "canEdit": true, "canGive": true, "role": system})
		verify(!view.isChangeable, "The system role itself stays")
		verify(view.isTemplateChangeable)
		verify(view.isTemplatePageShown)
		verify(view.isContractsPageShown)
		compare(view.grantedRoleIds, ["operator"])

		// The same role read again keeps the changes of the form
		view.grantedRoleIds = ["operator", "reader"]
		view.role = {"roleId": "Partner", "name": "Partner", "isSystem": true, "ownerTenantId": "", "grantedRoleIds": ["operator"], "isPartyRole": true, "isLinkRole": true}
		compare(view.grantedRoleIds, ["operator", "reader"])
		view.grantedRoleIds = ["operator"]

		// A role of the organization created for it is added once the roles are read again, to be saved
		view.rolesKnownBefore = ["operator", "reader"]
		client.grantableRoles = [{"roleId": "operator"}, {"roleId": "reader"}, {"roleId": "viewer"}]
		client.grantableRolesReceived()
		compare(view.grantedRoleIds, ["operator", "viewer"])
		verify(view.isTemplateChanged)
		compare(view.rolesKnownBefore, [], "Added once")

		let foreign = {"roleId": "theirs", "name": "Theirs", "isSystem": false, "ownerTenantId": "them"}
		view.role = foreign
		verify(!view.isTemplateChangeable)
		verify(!view.isTemplatePageShown, "A role of another organization has no template of this one")
	}

	// The page lists the roles given only and counts what they give; the others are offered to add, a role
	// read no more stays listed to be removed
	function test_theTemplatePageListsTheRolesGiven(){
		let client = createTemporaryObject(grantableClientComp, testCase)
		let form = createTemporaryObject(roleFormComp, testCase, {"contractsApiClient": client, "grantedRoleIds": ["operator", "removed"]})
		let page = createTemporaryObject(templatePageComp, testCase, {"roleView": form})
		verify(page.__isLoading, "The roles are being read")

		client.grantableRoles = [{"roleId": "operator", "name": "Operator", "permissionIds": ["a", "b"], "excludedPermissionIds": ["admin"]},
			{"roleId": "viewer", "name": "Viewer", "description": "Reads", "permissionIds": ["a"], "excludedPermissionIds": []}]
		client.grantableRolesReceived()
		verify(!page.__isLoading)
		compare(page.__rows.length, 2)
		compare(page.__rows[0].name, "Operator")
		compare(page.__rows[1].id, "removed")
		compare(page.__rows[1].permissions, "Not available")
		compare(page.__givenCount, 2)
		compare(page.__excludedCount, 1)

		let available = page.__availableItems()
		compare(available.length, 1, "The roles given are not offered again")
		compare(available[0].id, "viewer")
		compare(available[0].title, "Viewer")

		page.addRoles(["viewer", "operator"])
		compare(form.grantedRoleIds, ["operator", "removed", "viewer"])
		compare(page.__rows.length, 3)
		compare(page.__givenCount, 2, "The viewer gives nothing the operator does not")
		compare(page.__availableItems().length, 0)

		page.__filterText = "read"
		page.__fillRows()
		compare(page.__rows.length, 1, "The filter matches the description")
		compare(page.__rows[0].id, "viewer")
		compare(page.__givenCount, 2, "The filter changes the rows, not what the roles give")

		page.__filterText = ""
		page.removeRoles(["operator", "removed"])
		compare(form.grantedRoleIds, ["viewer"])
		compare(page.__rows.length, 1)
		compare(page.__givenCount, 1)
		compare(page.__excludedCount, 0)
	}

	Component {
		id: grantableClientComp

		QtObject {
			property var grantableRoles: []
			property var requestedTenantIds: []
			property var partyRoles: []

			signal partyRolesReceived()
			signal grantableRolesReceived()
			signal grantableRolesFailed(string message)
			signal requestFailed(string message)

			function fetchGrantableRoles(tenantId) {
				var ids = requestedTenantIds.slice()
				ids.push(tenantId)
				requestedTenantIds = ids
			}
		}
	}

	Component {
		id: roleFormComp

		QtObject {
			property var contractsApiClient: null
			property string tenantId: ""
			property var grantedRoleIds: []
			property bool isTemplateAutoGiven: false
			property bool isTemplateChangeable: true
			property bool canCreateOrganizationRoles: false
		}
	}

	Component {
		id: templatePageComp

		PartyRoleTemplatePage {
			width: 800
			height: 500
		}
	}

	Component {
		id: partyRoleViewComp

		PartyRoleView {
			width: 900
			height: 600
		}
	}

	Component {
		id: grantableFailedSpyComp

		SignalSpy {
			signalName: "grantableRolesFailed"
		}
	}

	Component {
		id: grantableSpyComp

		SignalSpy {
			signalName: "grantableRolesReceived"
		}
	}

	Component {
		id: targetsSpyComp

		SignalSpy {
			signalName: "allocationTargetsReceived"
		}
	}

	Component {
		id: givenSpyComp

		SignalSpy {
			signalName: "permissionsGivenToMany"
		}
	}
}
