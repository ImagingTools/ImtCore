import QtQuick 2.12
import QtTest 1.12
import imtauthgui 1.0
import imtqmltest 1.0
import imtdocgui 1.0
import imtnotifygui 1.0
import Acf 1.0
import imtcontrols 1.0

TestCase {
	id: testCase

	name: "ContractView"
	when: windowShown

	// Opened dialogs get their items: the tests read and answer them
	Component {
		id: testDialogViewComp

		DialogTestView {
		}
	}

	property var attachmentSaves: []
	property var attachmentClosures: []

	Component {
		id: membersPageComp
		ContractMembersPage {}
	}

	Component {
		id: journalPageComp
		ContractJournalPage {}
	}

	// Records what the card sends; the answers are given by the test
	Component {
		id: contractsClientComp

		QtObject {
			property var contract: null
			property var privateInfo: null
			property var candidateRequests: []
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
			property var lastAnswer: null
			property var memberQuery: null
			property var memberRequests: []
			property var contractReply: null
			property var eventReply: null
			property var eventRequests: []
			property var attachmentRequests: []
			property var pageReplies: []

			function fetchContractPage(tenantId, request, callback) {
				pageReplies.push(callback)
			}

			signal commandSucceeded(string command, string contractId, int revision)
			signal commandFailed(string command, string errorMessage)
			signal contractNotified(string contractId, string tenantId, string sourceUserId, string sourceUserName)
			signal partyRolesReceived()
			signal contractTypesReceived()

			function fetchPartyRoles(tenantId, includeArchived){}
			function fetchContractTypes(tenantId, includeArchived){}
			function fetchPartyCandidatePage(tenantId, request, callback){
				candidateRequests.push({"tenant": tenantId, "request": request, "respond": callback})
			}
			function fetchContract(tenantId, contractId, callback){ contractReply = callback; contractReads++ }
			function fetchEvents(tenantId, contractId, request, callback){
				eventReply = callback
				eventReads++
				eventRequests.push({"query": [tenantId, contractId, request.offset, request.count], "eventTypes": request.eventTypes, "callback": callback})
			}
			function fetchAttachment(tenantId, contractId, attachmentId, callback){
				attachmentRequests.push({"query": [tenantId, contractId, attachmentId], "callback": callback})
			}
			function deliverContract(){ contractReply({"contract": contract, "privateInfo": privateInfo}, "") }
			function fetchContractMembers(tenantId, contractId, offset, count, callback){
				memberQuery = [tenantId, contractId, offset, count]
				memberRequests.push({"query": memberQuery, "callback": callback})
			}
			function setPrivateInfo(tenantId, contractId, info){ privateWrites.push(info) }
			function createContract(tenantId, draft){ lastCommand = "CreateContract"; lastDraft = draft }
			function updateContract(tenantId, contractId, revision, draft){ lastCommand = "UpdateContract"; lastDraft = draft; lastRevision = revision }
			function runCommand(command, tenantId, contractId, revision, comment){ lastCommand = command }
			function signContract(tenantId, contractId, revision, position){ lastCommand = "SignContract"; lastRevision = revision }
			function answerContract(tenantId, contractId, revision, isAccepted, comment){ lastCommand = "AnswerContract"; lastAnswer = {"isAccepted": isAccepted, "comment": comment} }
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

			// For the list of the contracts
			function hasAnyPermission(permissionIds) {
				return canViewContracts
			}
		}
	}

	// Every command is offered
	Component {
		id: commandsComp

		CommandsController {
			function commandIsEnabled(commandId){ return true }
			function getCommandProperty(commandId, propertyId){ return true }
		}
	}

	// The members of the organization as the server gives them, a portion at a time
	Component {
		id: memberClientComp

		QtObject {
			property var requests: []
			property var people: [{"kind": "Member", "userId": "u7", "userName": "Gina"}, {"kind": "Member", "userId": "u8", "userName": "Hugo"}]

			function fetchOrganizationMemberPage(tenantId, request, callback){
				requests.push({"tenantId": tenantId, "request": request})
				let rows = []
				for (let i = 0; i < people.length; ++i){
					if (request.userIds.length === 0 || request.userIds.indexOf(people[i].userId) >= 0)
						rows.push(people[i])
				}
				callback({"rows": rows.slice(request.offset, request.offset + request.count), "totalCount": rows.length}, "")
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
		id: permissionsPageComp

		ContractPermissionsPage {}
	}

	Component {
		id: attachmentSaveComp

		QtObject {
			property string dataStr
			property string fileExt
			property string currentFile
			property var nameFilters
			property var mimeTypes

			function open(){ testCase.attachmentSaves.push([currentFile, dataStr]) }
			function close(){ testCase.attachmentClosures.push([currentFile, dataStr]) }
		}
	}

	function init(){
		testCase.attachmentSaves = []
		testCase.attachmentClosures = []
		failOnWarning(/ReferenceError|TypeError/)
	}

	function createView(client, contractId, stateValues){
		let view = createTemporaryObject(viewComp, testCase.parent, {"tenantId": "me", "tenantName": "Me", "contractId": contractId,
			"contractsApiClient": client, "stateManager": createTemporaryObject(stateManagerComp, testCase, stateValues || {})})
		verify(view !== null, "The card is created")
		// The dialog starts the card once its parameters are set
		view.start()
		return view
	}

	function createAttachmentView(client, tenantId, contractId, attachments, privateAttachments){
		let view = createView(client, contractId)
		view.__attachmentExportDialogComp = attachmentSaveComp
		view.tenantId = tenantId
		view.contract = {"id": contractId, "isReadOnly": false, "attachments": attachments}
		view.privateInfo = {"attachments": privateAttachments || []}
		return view
	}

	function attachmentPayload(fileName, data){
		return {"fileName": fileName, "mimeType": "text/plain", "data": data}
	}

	function test_overlappingAttachmentRepliesStayWithTheirCardAndLatestClick(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let first = createAttachmentView(client, "one", "c1", [{"attachmentId": "old"}, {"attachmentId": "new"}])
		let second = createAttachmentView(client, "two", "c2", [{"attachmentId": "peer"}])
		first.downloadDocument("old")
		second.downloadDocument("peer")
		first.downloadDocument("new")
		compare(client.attachmentRequests.map(function(request){ return request.query }),
			[["one", "c1", "old"], ["two", "c2", "peer"], ["one", "c1", "new"]])

		client.attachmentRequests[1].callback(attachmentPayload("peer.txt", "cGVlcg=="), "")
		compare(testCase.attachmentSaves, [["peer.txt", "cGVlcg=="]])
		compare(first.__attachmentExportDialog, null)
		verify(second.__attachmentExportDialog !== null)
		client.attachmentRequests[0].callback(attachmentPayload("old.txt", "b2xk"), "")
		compare(testCase.attachmentSaves.length, 1)
		client.attachmentRequests[2].callback(attachmentPayload("new.txt", "bmV3"), "")
		compare(testCase.attachmentSaves, [["peer.txt", "cGVlcg=="], ["new.txt", "bmV3"]])
	}

	function test_roleLossDiscardsPendingAttachmentAndClearsAnOpenSaveDialog(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let view = createAttachmentView(client, "me", "c1", [], [{"attachmentId": "manual", "isInternal": true}])
		view.downloadDocument("manual")
		client.attachmentRequests[0].callback(attachmentPayload("manual.txt", "bWFudWFs"), "")
		compare(testCase.attachmentSaves.length, 1)
		view.stateManager.canViewContracts = false
		compare(view.__attachmentExportDialog, null)
		compare(testCase.attachmentClosures, [["manual.txt", ""]])

		view.stateManager.canViewContracts = true
		view.contract = {"id": "c1", "attachments": []}
		view.privateInfo = {"attachments": [{"attachmentId": "manual", "isInternal": true}]}
		view.downloadDocument("manual")
		compare(client.attachmentRequests.length, 2)
		view.stateManager.canViewContracts = false
		client.attachmentRequests[1].callback(attachmentPayload("late.txt", "bGF0ZQ=="), "")
		compare(testCase.attachmentSaves.length, 1)
		compare(view.__attachmentExportDialog, null)
		view.downloadDocument("manual")
		compare(client.attachmentRequests.length, 2, "The restricted card does not request the old private attachment")
	}

	function test_attachmentResponseCannotCrossTenantChangesOrRemovedFiles(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let view = createAttachmentView(client, "one", "c1", [{"attachmentId": "file"}])
		view.downloadDocument("file")
		view.tenantId = "two"
		view.tenantId = "one"
		client.attachmentRequests[0].callback(attachmentPayload("old-tenant.txt", "b2xk"), "")
		compare(testCase.attachmentSaves.length, 0)

		view.downloadDocument("file")
		view.contract = {"id": "c1", "isReadOnly": false, "attachments": []}
		client.attachmentRequests[1].callback(attachmentPayload("removed.txt", "b2xk"), "")
		compare(testCase.attachmentSaves.length, 0)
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
		compare(Object.keys(draft.parties[1]).sort(), ["kind", "roleId", "tenantId"])
		compare(draft.parties[1].kind, "Organization")
		compare(draft.links.length, 1)
		verify(!("signOrder" in draft) && !("signDeadline" in draft), "The draft has no signing order and no deadline")
	}

	// The groups of the organization make the contract internal: no partner, no links of the card, the acceptance of the users
	function test_groupsMakeAnInternalContract(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let view = createView(client, "")

		verify(!view.isInternal)
		view.setGroupParties(["g1", "g2"], {"g1": "Sales"})
		verify(view.isInternal)
		verify(!view.hasPartners)
		compare(view.parties.length, 3)
		compare(view.parties[1].tenantName, "Sales")
		compare(view.parties[2].tenantName, "g2", "A group without a known name shows its id")
		compare(view.links.length, 0, "The server links the organization with its groups")

		let draft = view.__buildDraft()
		compare(draft.parties[0].kind, "Organization")
		compare(draft.parties[1].kind, "Group")
		compare(draft.personalAcceptanceRequired, true)
		compare(draft.transitionPeriodDays, 30)

		view.setGroupParties(["g2"], {})
		compare(view.groupPartyIds(), ["g2"])
		view.setGroupParties([], {})
		verify(!view.isInternal)
		compare(view.parties.length, 1)
	}

	// A contract in force tells who gets its permissions: the users of the list, the group members, or both
	function test_theTextOfAContractInForceNamesItsRecipients(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let view = createView(client, "c1")
		view.contract = {"id": "c1", "state": "Active", "isInternal": true, "personalAcceptanceRequired": true, "parties": []}
		let organization = {"tenantId": "org", "tenantName": "Org", "kind": "Organization", "roleId": "", "roleName": "", "state": "Signed"}
		let audience = {"tenantId": "audience", "tenantName": "Users", "kind": "Audience", "roleId": "", "roleName": "", "state": "Signed"}
		let group = {"tenantId": "g1", "tenantName": "Sales", "kind": "Group", "roleId": "", "roleName": "", "state": "Signed"}

		view.parties = [organization, audience]
		verify(view.nextStepText().indexOf("Each user of the list gets") >= 0, view.nextStepText())
		view.parties = [organization, audience, group]
		verify(view.nextStepText().indexOf("The group members and the users of the list") >= 0, view.nextStepText())
		view.parties = [organization, group]
		verify(view.nextStepText().indexOf("Each group member gets") >= 0, view.nextStepText())
	}

	// The users of a list and a group of the organization take the permissions themselves: no receiver chooses groups for them.
	// Taking the permissions back names who loses them
	function test_thePermissionsOfAListOrAGroupNameWhoGetsThem(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let view = createView(client, "c1")
		view.contract = {"id": "c1", "state": "Active", "isInternal": true, "personalAcceptanceRequired": true,
			"parties": [{"tenantId": "me", "kind": "Organization"}, {"tenantId": "list-id", "kind": "Audience"},
						{"tenantId": "g1", "kind": "Group"}, {"tenantId": "partner", "kind": "Organization"}],
			"allocations": [{"allocationId": "a1", "grantorTenantId": "me", "granteeTenantId": "list-id", "permissionIds": []},
							{"allocationId": "a2", "grantorTenantId": "me", "granteeTenantId": "g1", "permissionIds": []},
							{"allocationId": "a3", "grantorTenantId": "me", "granteeTenantId": "partner", "permissionIds": []}]}
		let page = createTemporaryObject(permissionsPageComp, testCase, {"editor": view})

		compare(page.allocationRows.length, 3)
		compare(page.allocationRows[0].groups, "", "The users of the list choose no groups")
		compare(page.allocationRows[1].groups, "", "A group chooses no groups")
		compare(page.allocationRows[2].groups, "Set by receiver")

		let text = page.__takeBackText(page.allocationRows[0].granteeTenantId)
		verify(text.indexOf("users of the list") >= 0, text)
		text = page.__takeBackText(page.allocationRows[1].granteeTenantId)
		verify(text.indexOf("members of the group") >= 0, text)
		text = page.__takeBackText(page.allocationRows[2].granteeTenantId)
		verify(text.indexOf("other organization") >= 0, text)
	}

	// The party that left with its framework contract is signed still, but no longer bound; before the conclusion nobody is bound yet
	function test_aPartyThatLeftGivesNothing_data(){
		return [
			{"tag": "bound", "state": "Active", "isBound": true, "canGive": true},
			{"tag": "left", "state": "Active", "isBound": false, "canGive": false},
			{"tag": "not concluded", "state": "Signing", "isBound": false, "canGive": true}
		]
	}

	function test_aPartyThatLeftGivesNothing(data){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let view = createView(client, "c1", {})
		tryCompare(client, "contractReads", 1)

		client.contract = {"id": "c1", "name": "Supply", "initiatorTenantId": "me", "state": data.state, "revision": 2,
			"submittedAt": "2027-01-01T00:00:00Z", "signedAt": data.state === "Active" ? "2027-01-01T00:00:00Z" : null,
			"parties": [{"tenantId": "me", "tenantName": "Me", "state": "Signed", "isBound": data.isBound},
				{"tenantId": "partner", "tenantName": "Partner", "state": "Signed", "isBound": data.isBound}],
			"links": [{"linkId": "l1", "tenantAId": "me", "tenantBId": "partner", "isInForce": data.isBound}]}
		client.deliverContract()

		compare(view.canChangeOwnPermissions, data.canGive)
	}

	// The groups get permissions from a user who may change them; the answers of the users follow the rights that come late
	function test_theGroupsNeedTheRightToChangeThem(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let view = createView(client, "c1", {"canChangeOrganizationGroups": false, "canViewOrganizationGroups": false})
		tryCompare(client, "contractReads", 1)

		client.contract = {"id": "c1", "name": "Rules", "initiatorTenantId": "me", "state": "Active", "revision": 2,
			"isInternal": true, "personalAcceptanceRequired": true, "signedAt": "2027-01-01T00:00:00Z",
			"parties": [{"tenantId": "me", "tenantName": "Me", "state": "Signed", "isBound": true},
				{"tenantId": "g1", "tenantName": "Sales", "kind": "Group", "state": "Signed", "isBound": true}],
			"links": [{"linkId": "l1", "tenantAId": "me", "tenantBId": "g1", "isInForce": true}]}
		client.deliverContract()

		verify(!view.canChangeOwnPermissions, "Without the right to change the groups nothing is given or taken back")
		compare(view.linkedPartners().length, 0)
		verify(!view.canViewMembers)

		view.stateManager.canChangeOrganizationGroups = true
		view.stateManager.canViewOrganizationGroups = true
		verify(view.canChangeOwnPermissions)
		compare(view.linkedPartners().length, 1)
		compare(view.linkedPartners()[0].isGroup, true)
		verify(view.canViewMembers, "The rights coming after the contract show the answers of the users")
		verify(view.nextStepText().indexOf("accept") >= 0)
	}

	function test_contractMembersFetchesAPageAndKeepsTheGlobalUnansweredCount(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let editor = {"contractsApiClient": client, "tenantId": "t1", "contract": {"id": "c1", "personalAcceptanceRequired": true},
			"canEdit": true, "isConcluded": true, "canViewMembers": true}
		let page = createTemporaryObject(membersPageComp, testCase.parent, {"editor": editor})
		verify(page)
		page.updateGui()
		wait(0)
		compare(client.memberQuery, ["t1", "c1", 0, 50])
		client.memberRequests[0].callback({"members": [{"userId": "u1", "state": "Accepted"}],
			"memberCount": 51, "acceptedCount": 50, "unansweredCount": 1}, "")
		compare(page.memberRows.length, 1)
		verify(page.__canRemind)
	}

	// The journal is read a page at a time, the newest first: a filter asks the server for its kinds from the first page
	function test_contractJournalReadsPagesAndFilters(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let editor = {"contractsApiClient": client, "tenantId": "t1", "contract": {"id": "c1"}, "isMemberView": false}
		let page = createTemporaryObject(journalPageComp, testCase.parent, {"editor": editor})
		verify(page)
		page.updateGui()
		wait(0)
		compare(client.eventRequests.length, 1)
		compare(client.eventRequests[0].query, ["t1", "c1", 0, 50])
		compare(client.eventRequests[0].eventTypes.length, 0, "Every kind without a filter")
		client.eventRequests[0].callback({"events": [{"id": "e2", "eventType": "Signed", "tenantName": "Org", "isPrivate": true},
			{"id": "e1", "eventType": "Created"}], "totalCount": 120}, "")
		compare(page.eventRows.length, 2)
		compare(page.eventRows[0].id, "e2", "The order of the server is kept: the newest first")
		compare(page.eventRows[0].organization, "Org")
		verify(page.eventRows[0].event.indexOf("internal") >= 0)

		let older = findChild(page, "ContractJournalNext")
		verify(older && older.enabled)
		older.clicked()
		compare(client.eventRequests.length, 2)
		compare(client.eventRequests[1].query, ["t1", "c1", 50, 50])
		client.eventRequests[1].callback({"events": [{"id": "e0", "eventType": "Updated"}], "totalCount": 120}, "")
		compare(page.eventRows[0].id, "e0")

		page.filterId = "Users"
		wait(0)
		compare(client.eventRequests.length, 3)
		compare(client.eventRequests[2].query, ["t1", "c1", 0, 50], "A new filter starts at the newest page")
		compare(client.eventRequests[2].eventTypes, ["TermsAccepted", "TermsDeclined", "AudienceAdded", "AudienceRemoved"])
		client.eventRequests[2].callback({"events": [], "totalCount": 0}, "")
		compare(page.eventRows.length, 0)
		verify(!findChild(page, "ContractJournalNext").visible)
	}

	function test_contractJournalIgnoresLateReadsAndMembers(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let page = createTemporaryObject(journalPageComp, testCase.parent,
			{"editor": {"contractsApiClient": client, "tenantId": "tA", "contract": {"id": "cA"}, "isMemberView": false}})
		verify(page)
		page.updateGui()
		wait(0)
		compare(client.eventRequests.length, 1)
		let old = client.eventRequests[0].callback
		page.editor = {"contractsApiClient": client, "tenantId": "tB", "contract": {"id": "cB"}, "isMemberView": false}
		wait(0)
		compare(client.eventRequests.length, 2)
		old({"events": [{"id": "old"}], "totalCount": 1}, "")
		compare(page.eventRows.length, 0, "The journal of the former contract is not shown")
		client.eventRequests[1].callback({"events": [{"id": "new"}], "totalCount": 1}, "")
		compare(page.eventRows[0].id, "new")

		page.editor = {"contractsApiClient": client, "tenantId": "tB", "contract": {"id": "cB"}, "isMemberView": true}
		page.updateGui()
		wait(0)
		compare(client.eventRequests.length, 2, "A member does not read the journal of the organization")
		compare(page.eventRows.length, 0)
	}

	function test_contractMemberReadsIgnoreOldContractAndOrganization(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		function editor(tenant, contract){
			return {"contractsApiClient": client, "tenantId": tenant, "contract": {"id": contract}, "canViewMembers": true}
		}
		let page = createTemporaryObject(membersPageComp, testCase.parent, {"editor": editor("tenantA", "contractA")})
		verify(page)
		page.updateGui()
		wait(0)
		compare(client.memberRequests.length, 1)
		let a = client.memberRequests[0].callback
		page.editor = editor("tenantB", "contractB")
		page.updateGui()
		wait(0)
		compare(client.memberRequests.length, 2)
		let b = client.memberRequests[1].callback
		a({"members": [{"userId": "old"}], "memberCount": 90}, "")
		verify(page.__loading, "The old result must not settle the current request")
		compare(page.memberRows.length, 0)
		b({"members": [{"userId": "current"}], "memberCount": 1}, "")
		compare(page.memberRows[0].id, "current")
		compare(page.__memberCount, 1)
		page.editor = {"contractsApiClient": client, "tenantId": "tenantB", "contract": {"id": "contractB"}, "canViewMembers": false}
		b({"members": [{"userId": "old"}], "memberCount": 90}, "")
		compare(page.memberRows.length, 0, "Loss of access invalidates a late result and clears the roster")
		compare(page.__memberCount, 0)
	}

	function test_roleLossClearsManagementPagesAndIgnoresPendingReads(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let view = createView(client, "c1")
		tryCompare(client, "contractReads", 1)
		let contract = {"id": "c1", "name": "Rules", "initiatorTenantId": "me", "state": "Active",
			"isInternal": true, "parties": [{"tenantId": "me"}, {"tenantId": "g1", "kind": "Group"}]}
		let adminReply = client.contractReply
		adminReply({"contract": contract, "privateInfo": {"notes": "management only"}}, "")
		let pages = findChild(view, "contractPages")
		verify(pages !== null)
		verify(pages.getIndexById("Members") >= 0)
		verify(pages.getIndexById("Responsible") >= 0)
		verify(pages.getIndexById("Journal") >= 0)
		pages.activatePage(pages.getIndexById("Members"))
		view.stateManager.canViewOrganizationGroups = false
		// The shown part is gone: the card goes back to the terms
		tryCompare(pages, "currentIndex", pages.getIndexById("Terms"))
		compare(pages.getIndexById("Members"), -1)
		verify(pages.getIndexById("Journal") >= 0, "Groups/View is not needed to read the journal")

		view.stateManager.canViewContracts = false
		verify(view.isMemberView)
		for (let pageId of ["Members", "SharedDocuments", "Responsible", "Journal", "Links", "References"])
			compare(pages.getIndexById(pageId), -1)
		compare(view.privateInfo, null)
		adminReply({"contract": contract, "privateInfo": {"notes": "late"}}, "")
		compare(view.contract, null)
		compare(view.privateInfo, null)

		tryCompare(client, "contractReads", 2)
		contract.isReadOnly = true
		contract.memberState = "Pending"
		client.contractReply({"contract": contract}, "")
		compare(view.memberState, "Pending")
		verify(pages.getIndexById("Permissions") >= 0)
		verify(pages.getIndexById("Documents") >= 0)
		compare(client.eventReads, 0, "The journal is read by its page when it is shown")
	}

	function test_contractNotificationRoutesAndUnsavedDocuments(){
		let type = "TestTenantContract"
		NotificationTypeRegistry.registerRoute(type, "Tenants/Contract/{organization}/{id}", "Tenants/Contract/{id}")
		let item = {"id": "test-notification", "subjectTypeId": type, "subjectId": "c1", "arguments": []}
		compare(NotificationTypeRegistry.getRoute(item), "Tenants/Contract/c1")
		item.arguments = [{"id": "organization", "objectId": "other-test-tenant"}]
		compare(NotificationTypeRegistry.getRoute(item), "Tenants/Contract/other-test-tenant/c1")

		let service = {
			"getOpenedDocumentIds": function(){ return ["draft"] },
			"documentIsDirty": function(id){ return id === "draft" }
		}
		verify(MainDocumentService.registerDocumentService("test-contract-switch", service))
		try {
			verify(MainDocumentService.hasUnsavedDocuments(service))
			verify(!AuthorizationController.canSwitchTenantImplicitly(MainDocumentService.dirtyDocumentsExists()))
			let veto = function(request){ request.blocked = true }
			AuthorizationController.checkImplicitTenantSwitch.connect(veto)
			try {
				verify(!AuthorizationController.canSwitchTenantImplicitly(false), "Unregistered editors can also veto navigation")
			} finally {
				AuthorizationController.checkImplicitTenantSwitch.disconnect(veto)
			}
			verify(AuthorizationController.canSwitchTenantImplicitly(false))
			let spy = Qt.createQmlObject('import QtTest 1.12; SignalSpy {}', testCase)
			spy.target = NotificationCenter
			spy.signalName = "notificationOpened"
			NotificationCenter.open(item)
			compare(spy.count, 0)
			spy.destroy()
		}
		finally {
			MainDocumentService.unregisterDocumentService(service)
		}
	}

	function test_accountMenuDoesNotSwitchWithUnsavedDocument(){
		let panel = Qt.createQmlObject('import imtauthgui 1.0; UserPanel {}', testCase)
		let service = {
			"getOpenedDocumentIds": function(){ return ["draft"] },
			"documentIsDirty": function(id){ return id === "draft" }
		}
		verify(MainDocumentService.registerDocumentService("test-account-menu-switch", service))
		try {
			let attemptedSwitch = false
			let probe = function(request){ attemptedSwitch = true; verify(request.blocked) }
			AuthorizationController.checkImplicitTenantSwitch.connect(probe)
			try {
				let switchInProgress = AuthorizationController.__tenantSwitchInProgress
				panel.switchOrganization("test-other-organization")
				verify(attemptedSwitch)
				compare(AuthorizationController.__tenantSwitchInProgress, switchInProgress)
				verify(MainDocumentService.hasUnsavedDocuments(service))
			} finally {
				AuthorizationController.checkImplicitTenantSwitch.disconnect(probe)
			}
		} finally {
			MainDocumentService.unregisterDocumentService(service)
			panel.destroy()
		}
	}

	// A member without the right to see the contracts reads the terms and answers them for itself
	function test_aMemberAnswersTheTerms(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let view = createView(client, "c1", {"canViewContracts": false})
		tryCompare(client, "contractReads", 1)
		compare(client.eventReads, 0, "A member does not read the journal of the organization")

		client.contract = {"id": "c1", "name": "Rules", "initiatorTenantId": "me", "state": "Active", "revision": 2, "isReadOnly": true,
			"isInternal": true, "personalAcceptanceRequired": true, "memberState": "Pending", "signedAt": "2027-01-01T00:00:00Z",
			"parties": [{"tenantId": "me", "tenantName": "Me", "state": "Signed"},
				{"tenantId": "g1", "tenantName": "Sales", "kind": "Group", "state": "Signed"}]}
		client.deliverContract()

		verify(view.isMemberView)
		verify(!view.isEditable)
		verify(!view.canViewMembers)
		verify(view.nextStepText().indexOf("accept") >= 0)

		view.answerTerms(true, "")
		compare(client.lastCommand, "AnswerContract")
		compare(client.lastAnswer.isAccepted, true)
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
		client.deliverContract()

		verify(!view.isNew)
		verify(!view.isInitiator)
		verify(!view.isEditable)
		verify(view.isNegotiated)
		compare(view.myPartyState, "Reviewing")
		compare(view.links.length, 1)

		view.run("ApproveContract", "")
		compare(client.lastCommand, "ApproveContract")
	}

	// The terms change while the signature is asked for: the signature stays with the terms the user was shown
	// A right taken or given while the contract is open: the fields and the commands follow
	function test_theRightsAreFollowedWhileTheContractIsOpen(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let view = createView(client, "c1", {"canEditContracts": false, "canSignContracts": false})
		client.contract = {"id": "c1", "name": "Supply", "initiatorTenantId": "me", "state": "Negotiation", "revision": 1,
			"submittedAt": "2026-01-01T00:00:00Z",
			"parties": [{"tenantId": "me", "tenantName": "Me", "state": "Reviewing"},
				{"tenantId": "other", "tenantName": "Other", "state": "Reviewing"}], "links": []}
		tryCompare(client, "contractReads", 1)
		client.deliverContract()
		verify(!view.isEditable)
		verify(!view.canSign)

		view.stateManager.canEditContracts = true
		view.stateManager.canSignContracts = true
		verify(view.isEditable)
		verify(view.canSign)

		view.stateManager.canEditContracts = false
		verify(!view.isEditable)
	}

	function test_theSignatureIsForTheShownTerms(){
		let previousDialogDecorator = Style.dialogDecorator
		let previousButtonDecorator = Style.buttonDecorator
		Style.dialogDecorator = dialogDecoratorComp
		Style.buttonDecorator = buttonDecoratorComp
		let dialogView = createTemporaryObject(dialogViewComp, testCase.parent)
		let client = createTemporaryObject(contractsClientComp, testCase)
		let view = createView(client, "c1")
		view.commandsController = createTemporaryObject(commandsComp, testCase)
		let contract = {"id": "c1", "name": "Supply", "initiatorTenantId": "other", "state": "Signing", "revision": 5,
			"parties": [{"tenantId": "other", "tenantName": "Other", "state": "Approved"},
				{"tenantId": "me", "tenantName": "Me", "state": "Approved"}], "links": []}
		client.contract = contract
		tryCompare(client, "contractReads", 1)
		client.deliverContract()

		view.commandActivated("Sign")
		tryVerify(function(){ return ModalDialogManager.topItem !== null && ModalDialogManager.topItem.revision === 5 }, 3000, "The signature is asked for")
		let dialog = ModalDialogManager.topItem
		tryVerify(function(){ return dialog.contentItem !== null })

		view.contract = Object.assign({}, contract, {"revision": 6})
		dialog.finished(Enums.ok)
		compare(client.lastCommand, "SignContract")
		compare(client.lastRevision, 5)

		while (ModalDialogManager.count > 0)
			ModalDialogManager.closeDialog()
		Style.dialogDecorator = previousDialogDecorator
		Style.buttonDecorator = previousButtonDecorator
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
		client.deliverContract()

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

	// The first item under the given one that has the given function or property and passes the check
	function findItem(item, member, check){
		for (let i = 0; i < item.children.length; i++){
			let child = item.children[i]
			let found = child[member] !== undefined && check(child) ? child : findItem(child, member, check)
			if (found)
				return found
		}
		return null
	}

	function loadEditable(client, revision){
		let view = createView(client, "c1")
		tryCompare(client, "contractReads", 1)
		client.contract = testCase.editableContract(revision)
		client.deliverContract()
		wait(50)
		tryCompare(client, "contractReads", 1)
		verify(view.isEditable)
		verify(!view.isDirty, "A loaded contract has no changes")
		return view
	}

	function test_aForeignProductContractIsReadOnly(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let view = createView(client, "c1")
		tryCompare(client, "contractReads", 1)
		let contract = testCase.editableContract(1)
		contract.productId = "OtherProduct"
		contract.isReadOnly = true
		client.contract = contract
		client.deliverContract()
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
		let page = createTemporaryObject(component, testCase.parent, {"contractsApiClient": client,
			"stateManager": createTemporaryObject(stateManagerComp, testCase), "model": {"m_id": "org"}})
		verify(page !== null)
		wait(0)
		verify(client.pageReplies.length > 0)

		client.pageReplies[client.pageReplies.length - 1]({"contracts": [{"id": "c1", "productId": "ProLife", "name": "Own"}], "totalCount": 1}, "")
		verify(!page.hasOtherProducts)
		compare(page.columnIds.indexOf("productId"), -1)
		compare(page.columnIds.length, page.columnNames.length)

		page.dataProvider.reload()
		client.pageReplies[client.pageReplies.length - 1]({"contracts": [{"id": "c1", "productId": "Puma", "name": "Own"},
			{"id": "c2", "productId": "ProLife", "name": "Other", "isReadOnly": true}], "totalCount": 2}, "")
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

	// A last day that does not exist is not sent as a contract without an end
	function test_aWrongDateIsNotSaved(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let view = createView(client, "c1")
		tryCompare(client, "contractReads", 1)
		client.contract = Object.assign(testCase.editableContract(3), {"validUntil": "2027-01-31T12:00:00.000Z", "termDays": 0})
		client.deliverContract()
		let pages = findChild(view, "contractPages")
		pages.activatePage(pages.getIndexById("Period"))
		tryVerify(function(){ return pages.getPageById("Period") !== null })
		let page = pages.getPageById("Period")
		verify(page.isValid())
		// The page filled its fields: the changes count from here
		wait(50)
		verify(!view.isDirty)
		let input = findItem(page, "applyText", function(item){ return item.dateStr === "31.01.2027" })
		verify(input)
		input.inputItem.text = "31.02.2027"
		verify(!input.applyText())
		verify(!page.isValid())
		tryCompare(view, "canSave", true)
		view.save()
		compare(client.lastCommand, "")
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
		compare(client.eventReads, 0, "The journal is read by its page when it is shown")
		let approved = testCase.editableContract(3)
		approved.parties[1].state = "Approved"
		client.contract = approved
		client.deliverContract()

		compare(view.contractParty("a").state, "Approved")
		compare(view.parties.length, 3, "The edits stay")
		verify(!view.hasConflict)
		verify(view.canSave)
	}

	// The journal page reads its first page when it is shown and the current page again after a change of the contract
	function test_theJournalPageReadsWhenShownAndAfterAChange(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let view = testCase.loadEditable(client, 3)
		compare(client.eventReads, 0)
		let pages = findChild(view, "contractPages")
		pages.activatePage(pages.getIndexById("Journal"))
		tryCompare(client, "eventReads", 1)
		compare(client.eventRequests[0].query, ["me", "c1", 0, 50])
		client.eventRequests[0].callback({"events": [{"id": "e1", "eventType": "Created"}], "totalCount": 1}, "")

		client.contractNotified("c1", "me", "u2", "Ann")
		tryCompare(client, "contractReads", 2)
		client.contract = testCase.editableContract(4)
		client.deliverContract()
		tryCompare(client, "eventReads", 2)
	}

	function test_otherOrganizationsDoNotReloadTheCard(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		testCase.loadEditable(client, 3)

		client.contractNotified("c1", "other", "u2", "Ann")
		wait(100)
		compare(client.contractReads, 1)
		compare(client.eventReads, 0)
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

	// The responsible page of a contract whose responsible person is Gina (u7)
	function openResponsiblePage(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		client.privateInfo = {"responsibleUserId": "u7", "internalNumber": "", "notes": "", "reminderDays": 0}
		let members = createTemporaryObject(memberClientComp, testCase)
		let view = testCase.loadEditable(client, 3)
		view.tenantApiClient = members
		let pages = findChild(view, "contractPages")
		verify(pages.getIndexById("Responsible") >= 0)
		pages.activatePage(pages.getIndexById("Responsible"))

		let select = null
		tryVerify(function(){ select = findChild(view, "ContractResponsibleSelect"); return select !== null }, 3000)
		let save = findChild(view, "ContractResponsibleSave")
		verify(save !== null)
		return {"client": client, "members": members, "view": view, "select": select, "save": save}
	}

	// The responsible person is chosen among the members a portion at a time; the assigned one is read by its ID
	function test_theResponsibleIsChosenAmongThePagedMembers(){
		let context = openResponsiblePage()
		let client = context.client
		let members = context.members
		let select = context.select
		tryCompare(select, "selectedText", "Gina", 3000)
		compare(select.selectedId, "u7")
		compare(members.requests[0].tenantId, "me")
		compare(members.requests[0].request.userIds, ["u7"])
		compare(members.requests[0].request.membersOnly, true)
		compare(members.requests[0].request.count, 1)

		// The choice offers only members, a portion at a time
		select.dataProvider.fetch("")
		let offer = members.requests[members.requests.length - 1].request
		compare(offer.membersOnly, true)
		compare(offer.userIds, [])
		compare(offer.count, select.dataProvider.pageSize)

		let save = context.save
		verify(!save.enabled, "Nothing to save before a choice")
		select.itemSelected("u8", {"id": "u8", "title": "Hugo", "name": "Hugo"})
		compare(select.selectedText, "Hugo")
		verify(save.enabled)
		save.clicked()
		compare(client.privateWrites, [{"responsibleUserId": "u8"}])
	}

	// The header names the step only to the user who may take it
	function test_theHeaderNamesTheOwnStep(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let view = testCase.loadEditable(client, 4)
		let step = findChild(view, "ContractOwnStep")
		compare(step.text, "Your step: read and sign revision 4")
		view.stateManager.canSignContracts = false
		compare(step.text, "Your step: read and approve revision 4")
		view.stateManager.canApproveContracts = false
		compare(step.text, "", "Who may neither approve nor sign has no step")
		view.stateManager.canSignContracts = true

		let contract = testCase.editableContract(4)
		contract.parties[0].state = "Approved"
		view.contract = contract
		compare(step.text, "Your step: sign revision 4")

		contract = testCase.editableContract(4)
		contract.parties[0].state = "Signed"
		view.contract = contract
		compare(step.text, "", "Signed, the others are waited for")

		contract = testCase.editableContract(4)
		contract.isChangesRequested = true
		view.contract = contract
		compare(step.text, "Your step: change the terms or withdraw the offer")

		contract = testCase.editableContract(4)
		contract.state = "Active"
		view.contract = contract
		compare(step.text, "")
	}

	// The responsible person is internal data of the organization: named in the header, read once, gone with the right
	function test_theHeaderNamesTheResponsible(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let members = createTemporaryObject(memberClientComp, testCase)
		client.privateInfo = {"responsibleUserId": "u7", "internalNumber": "", "notes": "", "reminderDays": 0}
		let view = testCase.loadEditable(client, 3)
		view.tenantApiClient = members
		let name = findChild(view, "ContractResponsibleName")
		let row = findChild(view, "ContractResponsibleRow")
		verify(row.visible)
		tryCompare(name, "text", "Gina")
		compare(members.requests.length, 1)
		view.privateInfo = {"responsibleUserId": "u7"}
		compare(members.requests.length, 1, "The same person is not read again")

		view.openResponsiblePage()
		let pages = findChild(view, "contractPages")
		compare(pages.currentIndex, pages.getIndexById("Responsible"))

		view.privateInfo = {"responsibleUserId": ""}
		compare(name.text, "organization owner")

		view.stateManager.canViewContracts = false
		verify(!row.visible)
		compare(view.responsibleUserName, "")
	}

	// The answer about the former person does not name the present one
	function test_aLateNameOfTheResponsibleIsDropped(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let answers = []
		let members = {"fetchOrganizationMemberPage": function(tenantId, request, callback){ answers.push(callback) }}
		let view = testCase.loadEditable(client, 3)
		view.tenantApiClient = members
		view.privateInfo = {"responsibleUserId": "u7"}
		view.privateInfo = {"responsibleUserId": "u8"}
		compare(answers.length, 2)
		answers[1]({"rows": [{"userId": "u8", "userName": "Hugo"}], "totalCount": 1}, "")
		answers[0]({"rows": [{"userId": "u7", "userName": "Gina"}], "totalCount": 1}, "")
		compare(view.responsibleUserName, "Hugo")
	}

	// A name that cannot be read is not replaced by an ID in the header
	function test_aRefusedNameOfTheResponsibleIsNotShown(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let answers = []
		let members = {"fetchOrganizationMemberPage": function(tenantId, request, callback){ answers.push(callback) }}
		let view = testCase.loadEditable(client, 3)
		view.tenantApiClient = members
		view.privateInfo = {"responsibleUserId": "u7"}
		answers[0](null, "Access denied")
		compare(view.responsibleUserName, "")
		verify(!findChild(view, "ContractResponsibleRow").visible)
	}

	// Cleared, the owner of the organization is responsible
	function test_aClearedResponsibleIsTheOwner(){
		let context = openResponsiblePage()
		tryCompare(context.select, "selectedText", "Gina", 3000)

		context.select.clearSelection()
		compare(context.select.selectedText, "")
		verify(context.save.enabled)
		context.save.clicked()
		compare(context.client.privateWrites, [{"responsibleUserId": ""}])
	}

	// The terms changed under the edits: they cannot be saved until the contract is reloaded
	function test_aNewRevisionUnderTheEditsIsAConflict(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let view = testCase.loadEditable(client, 3)
		view.addParty("b", "B", "customer", "Customer")
		tryCompare(view, "isDirty", true)

		client.contract = testCase.editableContract(4)
		client.deliverContract()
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
		client.deliverContract()
		compare(view.draft.name, "Supply 2")
		wait(50)
		verify(!view.isDirty)
	}

	// The answer of another card does not touch this one
	function test_anotherContractIsIgnored(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let view = createView(client, "c1")

		client.contract = {"id": "c2", "name": "Other", "initiatorTenantId": "me", "state": "Draft", "parties": []}
		tryCompare(client, "contractReads", 1)
		client.deliverContract()

		verify(view.contract === null)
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
		DialogDecorator {
		}
	}

	Component {
		id: buttonDecoratorComp
		ButtonDecorator {
		}
	}

	// The choice of a party opens when the server counts an organization to offer, without the parties already chosen;
	// the card reads no candidates itself
	function test_partyChoiceOpensWhenThereIsACandidate(){
		let previousDialogDecorator = Style.dialogDecorator
		let previousButtonDecorator = Style.buttonDecorator
		Style.dialogDecorator = dialogDecoratorComp
		Style.buttonDecorator = buttonDecoratorComp
		let dialogView = createTemporaryObject(dialogViewComp, testCase.parent)
		let client = createTemporaryObject(contractsClientComp, testCase)
		let view = createView(client, "")
		compare(client.candidateRequests.length, 0, "The card reads no candidates when it opens")
		view.parties = [{"tenantId": "me", "tenantName": "Me", "kind": "Organization"}, {"tenantId": "p1", "tenantName": "Partner", "kind": "Organization"}]

		view.openPartyChoice()
		compare(client.candidateRequests.length, 1)
		let read = client.candidateRequests[0]
		compare(read.tenant, "me")
		compare(read.request.count, 0, "Only counted")
		compare(read.request.offset, 0)
		compare(read.request.text, "")
		compare(read.request.excludedTenantIds, ["me", "p1"])
		read.respond({"candidates": [], "totalCount": 0}, "")
		compare(ModalDialogManager.count, 0, "Nothing to offer: no choice")

		view.openPartyChoice()
		client.candidateRequests[1].respond(null, "No right")
		compare(ModalDialogManager.count, 0, "A failed count opens no choice")

		view.openPartyChoice()
		client.candidateRequests[2].respond({"candidates": [], "totalCount": 3}, "")
		tryCompare(ModalDialogManager, "count", 1)
		tryVerify(function(){ return ModalDialogManager.topItem !== null && ModalDialogManager.topItem.excludedTenantIds !== undefined }, 3000, "The choice opens")
		let dialog = ModalDialogManager.topItem
		compare(dialog.tenantId, "me")
		compare(dialog.excludedTenantIds, ["me", "p1"])
		verify(dialog.contractsApiClient === client)
		compare(client.candidateRequests.length, 3, "The choice reads the candidates only when it is opened")

		while (ModalDialogManager.count > 0)
			ModalDialogManager.closeDialog()
		Style.dialogDecorator = previousDialogDecorator
		Style.buttonDecorator = previousButtonDecorator
	}

	// A portion of the candidates sends every condition, so an optional number left out never goes as 0
	function test_partyCandidatePageSendsEveryCondition(){
		let component = Qt.createComponent("qrc:/qml/imtguigql/GqlBasedContractsApiClient.qml")
		let client = createTemporaryObject(component, testCase)
		GqlTestTransport.reset()
		GqlTestTransport.responseBody = '{"data":{"GetContractPartyCandidates":{"candidates":[{"tenantId":"t2","tenantName":"Beta","channel":"AddressBook"}],"totalCount":31}}}'

		let answer = null
		client.fetchPartyCandidatePage("me", {"text": "be", "excludedTenantIds": ["p1", "p2"], "offset": 20, "count": 20}, function(data, errorText){
			answer = {"data": data, "errorText": errorText}
		})
		tryVerify(function(){ return answer !== null })
		let request = GqlTestTransport.parseLastRequest()
		verify(request.parsed, "server-side parser rejected: " + GqlTestTransport.lastRequestBody)
		compare(request.commandId, "GetContractPartyCandidates")
		compare(request.params.input.tenantId, "me")
		compare(request.params.input.text, "be")
		compare(request.params.input.excludedTenantIds, ["p1", "p2"])
		compare(request.params.input.offset, 20)
		compare(request.params.input.count, 20)
		compare(answer.data.totalCount, 31)
		compare(answer.data.candidates.length, 1)
		compare(answer.data.candidates[0].tenantName, "Beta")

		// The count only, and a request without a count asks for one
		client.fetchPartyCandidatePage("me", {"count": 0}, function(data, errorText){})
		compare(GqlTestTransport.parseLastRequest().params.input.count, 0)
		client.fetchPartyCandidatePage("me", {}, function(data, errorText){})
		compare(GqlTestTransport.parseLastRequest().params.input.count, 1)
		compare(GqlTestTransport.parseLastRequest().params.input.excludedTenantIds, [])

		GqlTestTransport.responseBody = '{"data":{"GetContractPartyCandidates":{"errorMessage":"No right"}}}'
		let failure = ""
		client.fetchPartyCandidatePage("me", {"count": 20}, function(data, errorText){
			failure = data === null ? errorText : "answered"
		})
		tryVerify(function(){ return failure !== "" })
		compare(failure, "No right")
	}

	// A portion of the counterparties sends every condition, so an optional number left out never goes as 0
	function test_counterpartyPageSendsEveryCondition(){
		let component = Qt.createComponent("qrc:/qml/imtguigql/GqlBasedContractsApiClient.qml")
		let client = createTemporaryObject(component, testCase)
		GqlTestTransport.reset()
		GqlTestTransport.responseBody = '{"data":{"GetCounterparties":{"counterparties":[{"id":"t2","name":"Beta","kind":"Organization","isActive":true,'
			+ '"isInAddressBook":true,"activeContractCount":2,"pendingContractCount":1,"endedContractCount":0,"since":"2026-01-01T12:00:00.000Z"}],"totalCount":31}}}'

		let answer = null
		client.fetchCounterpartyPage("me", {"text": "be", "activeOnly": true, "offset": 20, "count": 20}, function(data, errorText){
			answer = {"data": data, "errorText": errorText}
		})
		tryVerify(function(){ return answer !== null })
		let request = GqlTestTransport.parseLastRequest()
		verify(request.parsed, "server-side parser rejected: " + GqlTestTransport.lastRequestBody)
		compare(request.commandId, "GetCounterparties")
		compare(request.params.input.tenantId, "me")
		compare(request.params.input.text, "be")
		compare(request.params.input.activeOnly, true)
		compare(request.params.input.offset, 20)
		compare(request.params.input.count, 20)
		compare(answer.data.totalCount, 31)
		compare(answer.data.counterparties.length, 1)
		compare(answer.data.counterparties[0].name, "Beta")
		compare(answer.data.counterparties[0].activeContractCount, 2)

		// The count only, and a request without a count asks for one
		client.fetchCounterpartyPage("me", {"count": 0}, function(data, errorText){})
		compare(GqlTestTransport.parseLastRequest().params.input.count, 0)
		client.fetchCounterpartyPage("me", {}, function(data, errorText){})
		compare(GqlTestTransport.parseLastRequest().params.input.count, 1)
		compare(GqlTestTransport.parseLastRequest().params.input.activeOnly, false)

		GqlTestTransport.responseBody = '{"data":{"GetCounterparties":{"errorMessage":"No right"}}}'
		let failure = ""
		client.fetchCounterpartyPage("me", {"count": 20}, function(data, errorText){
			failure = data === null ? errorText : "answered"
		})
		tryVerify(function(){ return failure !== "" })
		compare(failure, "No right")
	}

	function test_theComponentsCompile_data(){
		return [
			{"tag": "ContractPartyDialog"}, {"tag": "ContractReasonDialog"}, {"tag": "ContractSignDialog"},
			{"tag": "ContractAllocationDialog"}, {"tag": "PartyRoleContractsPage"}, {"tag": "PartyRoleTemplatePage"}, {"tag": "ContractReferenceDialog"}, {"tag": "ContractRoleSlotDialog"}, {"tag": "ContractPartyCandidateDataProvider"}, {"tag": "OrganizationMemberDataProvider"}, {"tag": "CounterpartyListDataProvider"}, {"tag": "AddressBookDataProvider"}, {"tag": "TenantCounterpartiesPage"},
			{"tag": "PartnerInviteDialog"}, {"tag": "PartnerPermissionsDialog"}, {"tag": "TenantContractsPage"}, {"tag": "ChoiceModel"},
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

	// A portion of the list sends every condition, so an optional field left out never goes as 0 or false by chance
	function test_contractPageSendsEveryCondition(){
		let component = Qt.createComponent("qrc:/qml/imtguigql/GqlBasedContractsApiClient.qml")
		let client = createTemporaryObject(component, testCase)
		GqlTestTransport.reset()
		GqlTestTransport.responseBody = '{"data":{"GetContracts":{"contracts":[{"id":"c2","number":"K-2","name":"Frame"}],"totalCount":41}}}'

		let answer = null
		client.fetchContractPage("me", {"text": "fra", "sentOnly": true, "excludedContractId": "c1", "offset": 20, "count": 20}, function(data, errorText){
			answer = {"data": data, "errorText": errorText}
		})
		tryVerify(function(){ return answer !== null })
		let query = JSON.parse(GqlTestTransport.lastRequestBody).query
		verify(/GetContracts/.test(query), query)
		verify(/text:\s*"fra"/.test(query), query)
		verify(/sentOnly:\s*true/.test(query), query)
		verify(/excludedContractId:\s*"c1"/.test(query), query)
		verify(/myGroupsOnly:\s*false/.test(query), query)
		verify(/offset:\s*20/.test(query), query)
		verify(/count:\s*20/.test(query), query)
		let request = GqlTestTransport.parseLastRequest()
		verify(request.parsed, "server-side parser rejected: " + GqlTestTransport.lastRequestBody)
		compare(request.commandId, "GetContracts")
		compare(request.params.input.excludedContractId, "c1")
		compare(request.params.input.counterpartyId, "")
		compare(answer.data.totalCount, 41)

		// The contracts with one counterparty
		client.fetchContractPage("me", {"counterpartyId": "t2", "count": 20}, function(data, errorText){})
		compare(GqlTestTransport.parseLastRequest().params.input.counterpartyId, "t2")
		compare(answer.data.contracts.length, 1)
		compare(answer.data.contracts[0].id, "c2")
	}

	// The groups receiving the permissions are read with a portion of no contracts
	function test_receivedGroupsAskForNoContracts(){
		let component = Qt.createComponent("qrc:/qml/imtguigql/GqlBasedContractsApiClient.qml")
		let client = createTemporaryObject(component, testCase)
		GqlTestTransport.reset()
		GqlTestTransport.responseBody = '{"data":{"GetContracts":{"contracts":[],"totalCount":5000,"receivedGroupIds":["g1","g2"]}}}'

		let groupIds = null
		client.fetchReceivedGroups("me", function(data, errorText){
			groupIds = data
		})
		tryVerify(function(){ return groupIds !== null })
		let query = JSON.parse(GqlTestTransport.lastRequestBody).query
		verify(/count:\s*0/.test(query), query)
		compare(groupIds, ["g1", "g2"])

		GqlTestTransport.responseBody = '{"data":{"GetContracts":{"errorMessage":"No right"}}}'
		let failure = ""
		client.fetchReceivedGroups("me", function(data, errorText){
			failure = data === null ? errorText : "answered"
		})
		tryVerify(function(){ return failure !== "" })
		compare(failure, "No right")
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

	// Every command on a catalog is answered with its own number, a refused one with its error
	function test_theCatalogCommandsAreAnsweredByTheirNumbers(){
		let component = Qt.createComponent("qrc:/qml/imtguigql/GqlBasedContractsApiClient.qml")
		let client = createTemporaryObject(component, testCase)
		let answers = []
		client.catalogRequestFinished.connect(function(requestId, itemId, errorMessage){ answers.push([requestId, itemId, errorMessage]) })
		let first = client.nextRequestId()
		let second = client.nextRequestId()
		verify(first !== 0 && first !== second)

		GqlTestTransport.reset()
		GqlTestTransport.responseBody = '{"data":{"SavePartyRole":{"success":true,"itemId":"r1"}}}'
		client.savePartyRole("me", {"roleId": "", "name": "Without a number"})
		client.savePartyRole("me", {"roleId": "", "name": "Carrier"}, first)
		tryVerify(function(){ return answers.length === 1 })
		compare(answers[0], [first, "r1", ""])

		GqlTestTransport.responseBody = '{"data":{"SavePartyRole":{"success":false,"errorMessage":"The name is taken"}}}'
		client.savePartyRole("me", {"roleId": "", "name": "Carrier"}, second)
		tryVerify(function(){ return answers.length === 2 })
		compare(answers[1], [second, "", "The name is taken"])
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

		// The roles to give change the permissions given in the contracts: without giving them nothing is saved
		view.canGive = false
		verify(!view.isTemplateChangeable)
		verify(!view.isSavable)
		verify(!view.save())
		view.canGive = true

		let foreign = {"roleId": "theirs", "name": "Theirs", "isSystem": false, "ownerTenantId": "them"}
		view.role = foreign
		verify(!view.isTemplateChangeable)
		verify(!view.isTemplatePageShown, "A role of another organization has no template of this one")
	}

	// Saving asks first when it takes back what the saved template gave: a role taken out, or the template of another product
	function test_takingRolesBackIsConfirmed(){
		let client = createTemporaryObject(grantableClientComp, testCase)
		let own = {"roleId": "sub", "name": "Subscriber", "isSystem": false, "ownerTenantId": "me", "grantedRoleIds": ["operator"], "isPartyRole": true, "isLinkRole": true}
		let view = createTemporaryObject(partyRoleViewComp, testCase, {"contractsApiClient": client, "tenantId": "me", "canEdit": true, "canGive": true, "role": own})
		compare(view.__takeBackText(), "", "Nothing changed")

		view.grantedRoleIds = ["operator", "reader"]
		compare(view.__takeBackText(), "", "A role added takes nothing back")

		view.grantedRoleIds = ["reader"]
		verify(view.__takeBackText() !== "", "A role taken out is taken back")

		view.role = {"roleId": "sub2", "name": "Other", "isSystem": false, "ownerTenantId": "me", "grantedRoleIds": ["remote"],
					 "templateProductId": "OtherProduct", "isPartyRole": true, "isLinkRole": true}
		verify(view.isTemplateOfOtherProduct)
		view.grantedRoleIds = ["remote", "reader"]
		verify(view.__takeBackText().indexOf("OtherProduct") >= 0, "The template moves from the other product")

		view.role = null
		view.grantedRoleIds = ["reader"]
		compare(view.__takeBackText(), "", "A new role has given nothing")
	}

	// Roles chosen that give nothing in a contract are told apart from no roles chosen
	function test_aTemplateGivingNothingIsToldApart(){
		let client = createTemporaryObject(targetsClientComp, testCase)
		let form = createTemporaryObject(contractsRoleFormComp, testCase, {"contractsApiClient": client, "savedTemplatePermissionIds": [], "savedGrantedRoleIds": ["onlyOut"]})
		let page = createTemporaryObject(contractsPageComp, testCase, {"roleView": form})
		verify(!page.__hasTemplate)
		verify(page.__hasGrantedRoles)
		verify(page.__statusText !== "No roles are given yet")

		form.savedGrantedRoleIds = []
		verify(!page.__hasGrantedRoles)
		compare(page.__statusText, "No roles are given yet")
	}

	// A system type is the same for every organization: it sets only its own roles of the parties, and gets back the system ones
	function test_aSystemTypeTakesTheRolesOfTheOrganization(){
		let client = createTemporaryObject(typesClientComp, testCase)
		let system = {"typeId": "Supply", "name": "Supply", "isSystem": true, "ownerTenantId": "", "linkScheme": "Mesh",
					  "roleSlots": [{"roleId": "Supplier", "minCount": 1, "maxCount": 1}], "hasOwnRoles": true}
		let view = createTemporaryObject(typeViewComp, testCase, {"contractsApiClient": client, "tenantId": "me", "canEdit": true, "contractType": system})
		verify(!view.isChangeable, "The terms of the system type stay")
		verify(view.areRolesChangeable)
		verify(view.hasOwnRoles)

		let sentIds = []
		view.saveSent.connect(function(requestId){ sentIds.push(requestId) })
		view.setSlot("Buyer", 1, 0)
		verify(view.save())
		compare(client.savedTypes.length, 1)
		compare(client.savedTypes[0].typeId, "Supply")
		compare(client.savedTypes[0].roleSlots.length, 2)
		verify(client.savedTypes[0].resetRoles !== true)

		view.resetRoles()
		compare(client.savedTypes.length, 2)
		compare(client.savedTypes[1].typeId, "Supply")
		verify(client.savedTypes[1].resetRoles === true)
		compare(sentIds, [1, 2], "The editor waits for the reset as for a saving")
		compare(client.requestIds, sentIds)

		// Without the right to edit the types nothing is changed or sent
		view.canEdit = false
		verify(!view.areRolesChangeable)
		verify(!view.save())
		view.resetRoles()
		compare(client.savedTypes.length, 2)

		// A type of another organization stays as it is
		view.canEdit = true
		view.contractType = {"typeId": "theirs", "name": "Theirs", "isSystem": false, "ownerTenantId": "them", "roleSlots": []}
		verify(!view.areRolesChangeable)
		verify(!view.save())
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

	// One reading of the parties at a time: an answer started before the filter changed is dropped and the list read again
	function test_theContractsPageReadsOnePortionAtATime(){
		let client = createTemporaryObject(targetsClientComp, testCase)
		let form = createTemporaryObject(contractsRoleFormComp, testCase, {"contractsApiClient": client})
		let page = createTemporaryObject(contractsPageComp, testCase, {"roleView": form})

		page.refresh()
		compare(client.offsets, [0])
		page.refresh()
		compare(client.offsets, [0], "No second reading while one runs")

		client.allocationTargets = [{"contractId": "stale", "granteeTenantId": "p"}]
		client.allocationTargetsTotalCount = 1
		client.allocationTargetsReceived()
		compare(page.__targets.length, 0, "The answer to the old filter is dropped")
		compare(client.offsets, [0, 0], "The list is read again")

		client.allocationTargets = [{"contractId": "c1", "granteeTenantId": "p"}]
		client.allocationTargetsTotalCount = 120
		client.allocationTargetsReceived()
		compare(page.__targets.length, 1)
		compare(page.__targets[0].contractId, "c1")
		verify(!page.__isLoading)

		page.__loadMore()
		compare(client.offsets, [0, 0, 1])
		page.__loadMore()
		compare(client.offsets, [0, 0, 1], "The next portion waits for the one asked for")

		// A failed reading ends the loading and lets the list be read again
		client.requestFailed("No access")
		verify(!page.__isLoadingMore)
		page.refresh()
		compare(client.offsets, [0, 0, 1, 0])
	}

	Component {
		id: targetsClientComp

		QtObject {
			property var allocationTargets: []
			property int allocationTargetsTotalCount: 0
			property int allocationTargetsNotGivenCount: 0
			property var offsets: []

			signal allocationTargetsReceived()
			signal permissionsGivenToMany(var results)
			signal requestFailed(string message)
			signal commandFailed(string command, string errorMessage)

			function fetchAllocationTargets(tenantId, templateRoleId, filter, offset, count) {
				var values = offsets.slice()
				values.push(offset)
				offsets = values
			}
		}
	}

	Component {
		id: contractsRoleFormComp

		QtObject {
			property var contractsApiClient: null
			property string tenantId: "me"
			property var role: ({"roleId": "subscriber"})
			property var savedTemplatePermissionIds: ["a"]
			property var savedGrantedRoleIds: ["a"]
			property bool isTemplateChanged: false

			function openTemplatePage() {}
		}
	}

	Component {
		id: contractsPageComp

		PartyRoleContractsPage {
			width: 800
			height: 500
		}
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

			// The page Contracts of a saved role reads its parties
			function fetchAllocationTargets(tenantId, templateRoleId, filter, offset, count) {}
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
		id: typesClientComp

		QtObject {
			property var partyRoles: [{"roleId": "Supplier", "name": "Supplier", "isPartyRole": true}, {"roleId": "Buyer", "name": "Buyer", "isPartyRole": true}]
			property var contractTypes: []
			property var savedTypes: []

			property int lastRequestId: 0
			property var requestIds: []

			signal catalogItemSaved(string catalog, string itemId)
			signal catalogRequestFinished(int requestId, string itemId, string errorMessage)
			signal commandFailed(string command, string errorMessage)
			signal requestFailed(string message)

			function nextRequestId() {
				lastRequestId++
				return lastRequestId
			}
			function saveContractType(tenantId, contractType, requestId) {
				requestIds.push(requestId)
				var types = savedTypes.slice()
				types.push(contractType)
				savedTypes = types
			}
		}
	}

	Component {
		id: typeViewComp

		ContractTypeView {
			width: 900
			height: 600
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

	// The commands that act on the other parties at once ask first and run only on the yes
	function test_commandsThatActOnThePartiesAskFirst_data(){
		return [
			{"tag": "approve", "call": "approve", "command": "ApproveContract", "text": "revision 3"},
			{"tag": "revoke notice", "call": "revokeNotice", "command": "RevokeContractNotice", "text": "stays a party"},
			{"tag": "stop renewal", "call": "stopRenewal", "command": "GiveContractNonRenewalNotice", "text": "ends on"}
		]
	}

	function test_commandsThatActOnThePartiesAskFirst(data){
		createTemporaryObject(testDialogViewComp, testCase.parent)
		let client = createTemporaryObject(contractsClientComp, testCase)
		let view = createView(client, "c1")
		tryCompare(client, "contractReads", 1)
		client.contract = {"id": "c1", "name": "Supply", "initiatorTenantId": "other", "state": "Active", "revision": 3,
			"submittedAt": "2027-01-01T00:00:00Z", "periodEnd": "2027-12-31T00:00:00Z", "autoRenew": true,
			"parties": [{"tenantId": "other", "tenantName": "Other", "state": "Signed"},
				{"tenantId": "me", "tenantName": "Me", "state": "Signed"}],
			"links": [{"linkId": "l1", "tenantAId": "other", "tenantBId": "me", "isInForce": true}]}
		client.deliverContract()
		client.lastCommand = ""

		view[data.call]()
		tryCompare(ModalDialogManager, "count", 1)
		tryVerify(function(){ return ModalDialogManager.topItem !== null })
		let dialog = ModalDialogManager.topItem
		verify(dialog.message.indexOf(data.text) >= 0, dialog.message)
		dialog.finished(Enums.no)
		compare(client.lastCommand, "", "Not confirmed, nothing sent")
		ModalDialogManager.closeDialog()

		view[data.call]()
		tryCompare(ModalDialogManager, "count", 1)
		tryVerify(function(){ return ModalDialogManager.topItem !== null })
		ModalDialogManager.topItem.finished(Enums.yes)
		compare(client.lastCommand, data.command)
		ModalDialogManager.closeDialog()
	}

	// The roles of the system come back only after the yes: the reset is saved at once
	function test_theRolesOfTheSystemComeBackAfterTheYes(){
		createTemporaryObject(testDialogViewComp, testCase.parent)
		let client = createTemporaryObject(typesClientComp, testCase)
		let system = {"typeId": "Supply", "name": "Supply", "isSystem": true, "ownerTenantId": "", "linkScheme": "Mesh",
					  "roleSlots": [{"roleId": "Supplier", "minCount": 1, "maxCount": 1}], "hasOwnRoles": true}
		let view = createTemporaryObject(typeViewComp, testCase, {"contractsApiClient": client, "tenantId": "me", "canEdit": true, "contractType": system})

		view.confirmResetRoles()
		tryCompare(ModalDialogManager, "count", 1)
		tryVerify(function(){ return ModalDialogManager.topItem !== null })
		ModalDialogManager.topItem.finished(Enums.no)
		compare(client.savedTypes.length, 0, "Not confirmed, nothing saved")
		ModalDialogManager.closeDialog()

		view.confirmResetRoles()
		tryCompare(ModalDialogManager, "count", 1)
		tryVerify(function(){ return ModalDialogManager.topItem !== null })
		ModalDialogManager.topItem.finished(Enums.yes)
		compare(client.savedTypes.length, 1)
		verify(client.savedTypes[0].resetRoles === true)
		ModalDialogManager.closeDialog()

		// Without own roles there is nothing to reset and nothing to ask
		view.contractType = {"typeId": "Supply", "name": "Supply", "isSystem": true, "ownerTenantId": "", "linkScheme": "Mesh", "roleSlots": [], "hasOwnRoles": false}
		view.confirmResetRoles()
		wait(50)
		compare(ModalDialogManager.count, 0)
	}

	// The type shows its pages as tabs, as the other editors of the organization
	function test_theTypeShowsItsPagesAsTabs(){
		let client = createTemporaryObject(typesClientComp, testCase)
		let type = {"typeId": "Supply", "name": "Supply", "isSystem": false, "ownerTenantId": "me", "linkScheme": "Mesh",
					"roleSlots": [], "hasOwnRoles": false}
		let view = createTemporaryObject(typeViewComp, testCase.parent, {"contractsApiClient": client, "tenantId": "me", "canEdit": true, "contractType": type})
		let partiesTab = null
		tryVerify(function(){
			partiesTab = findChild(view, "Tab_Parties")
			return partiesTab !== null
		}, 2000)
		verify(partiesTab.visible)
	}

	// The card has five tabs; the parts of a tab are its second row
	function test_theCardHasFiveTabs(){
		let client = createTemporaryObject(contractsClientComp, testCase)
		let view = createView(client, "c1")
		tryCompare(client, "contractReads", 1)
		client.contractReply({"contract": {"id": "c1", "name": "Rules", "initiatorTenantId": "me", "state": "Active",
			"isInternal": true, "parties": [{"tenantId": "me"}, {"tenantId": "g1", "kind": "Group"}]}}, "")
		let pages = findChild(view, "contractPages")
		verify(pages.tabsOnTop)

		let tabs = []
		let parents = {}
		for (let i = 0; i < pages.pagesModel.count; i++){
			let item = pages.pagesModel.get(i)
			if (item.parentId === "")
				tabs.push(item.id)
			else
				parents[item.id] = item.parentId
		}
		compare(tabs, ["TermsTab", "PartiesTab", "Permissions", "FilesTab", "Journal"])
		compare(parents["Period"], "TermsTab")
		compare(parents["References"], "TermsTab")
		compare(parents["Members"], "PartiesTab")
		compare(parents["Responsible"], "PartiesTab")
		compare(parents["Documents"], "FilesTab")
		// The groups of the organization share no documents: the tab Files has one part and no second row
		compare(pages.getIndexById("SharedDocuments"), -1)

		// A tab shows its first part
		pages.activatePage(pages.getIndexById("PartiesTab"))
		compare(pages.currentIndex, pages.getIndexById("Parties"))
		let membersTab = findChild(pages, "SubTab_Members")
		verify(membersTab !== null && membersTab.visible)
	}
}
