import QtQuick 2.12
import QtTest 1.12
import Acf 1.0
import imtcontrols 1.0
import imtgui 1.0
import imtauthgui 1.0
import imtauthTenantsSdl 1.0

TestCase {
	id: testCase

	name: "TenantEditorPages"
	when: windowShown

	Component {
		id: editorComp

		TenantEditor {
			width: 800
			height: 600
		}
	}

	Component {
		id: emptyDataComp

		TenantData {
		}
	}

	Component {
		id: contractsClientComp

		ContractsApiClient {}
	}

	// Counts the reads of the roles of the parties
	Component {
		id: catalogsClientComp

		ContractsApiClient {
			property int roleReads: 0
			property var savedRoles: []
			property var savedTypes: []
			property var requestIds: []

			function savePartyRole(tenantId, role, requestId) {
				savedRoles.push(role)
				requestIds.push(requestId)
			}
			function saveContractType(tenantId, contractType, requestId) {
				savedTypes.push(contractType)
				requestIds.push(requestId)
			}

			function fetchPartyRoles(tenantId, includeArchived) {
				roleReads++
			}
		}
	}

	// The dialogs of the catalogs take their size from it, as in the application
	Component {
		id: dialogViewComp

		DialogManagerView {
			width: 1000
			height: 800
		}
	}

	Component {
		id: partyRoleDialogComp

		PartyRoleDialog {}
	}

	Component {
		id: contractTypeDialogComp

		ContractTypeDialog {}
	}

	Component {
		id: dialogHostComp

		InPlaceDialogHost {
			width: 1000
			height: 800
		}
	}

	Component {
		id: popupContainerComp

		PopupContainer {
			property var messages: []

			function addMessage(type, text, autoClose, id){
				messages.push([type, text])
			}
		}
	}

	// Keeps the contracts to open, answered later
	Component {
		id: openingContractsClientComp

		ContractsApiClient {
			property var opened: []

			function fetchContract(tenantId, contractId, callback) {
				opened.push({tenant: tenantId, contract: contractId, respond: callback})
			}
		}
	}

	Component {
		id: proposalsClientComp

		ContractProposalsApiClient {}
	}

	// Keep the counts of the badges, answered later
	Component {
		id: countingProposalsClientComp

		ContractProposalsApiClient {
			property var reads: []

			function fetchOrganizationProposals(tenantId, request, callback) {
				reads.push({tenant: tenantId, request: request, respond: callback})
			}
		}
	}

	Component {
		id: countingConnectionsClientComp

		UserConnectionsApiClient {
			property var reads: []

			function fetchUserConnectionRequests(tenantId, request, callback) {
				reads.push({tenant: tenantId, request: request, respond: callback})
			}
		}
	}

	// Keeps every read of the address book to be answered later
	Component {
		id: tenantClientComp

		TenantManagementApiClient {
			property var reads: []

			signal subscriptionConnectionCodesChanged(var notification)
			signal subscriptionsResumed()

			function fetchAddressBookPage(tenantId, request, callback) {
				reads.push({tenant: tenantId, request: request, respond: callback})
			}
		}
	}

	// What GetTenantRepresentation brings for the organization the user created
	Component {
		id: representationComp

		TenantData {
			m_id: "tenant-id"
			m_name: "Organization"
			m_ownerId: "user-id"
			m_creatorId: "user-id"
			m_currentUserId: "user-id"
			m_isActive: true
		}
	}

	Component {
		id: spyComp

		SignalSpy {
			signalName: "pageLoaded"
		}
	}

	// The view hosting the editor (SingleDocumentCollectionView): keeps the sub headers as "id:name"
	Component {
		id: headerHostComp

		Item {
			property var subHeaderNavigator: null
			property var headers: []

			function addDocumentSubHeader(headerId, name){
				let list = headers.slice()
				list.push(headerId + ":" + name)
				headers = list
			}

			function removeDocumentSubHeader(headerId){
				let list = []
				for (let i = 0; i < headers.length; i++){
					if (headers[i].indexOf(headerId + ":") === 0)
						break
					list.push(headers[i])
				}
				headers = list
			}

			function setDocumentSubHeaderName(headerId, name){
			}
		}
	}

	// The editor of a page, with no unsaved changes to ask about
	Component {
		id: pageEditorComp

		Item {
		}
	}

	function findItem(item, check){
		if (check(item)){
			return item
		}

		for (let i = 0; i < item.children.length; ++i){
			let found = findItem(item.children[i], check)
			if (found){
				return found
			}
		}

		return null
	}

	function openEditor(){
		let model = createTemporaryObject(emptyDataComp, testCase)
		let editor = createTemporaryObject(editorComp, testCase.parent, {"model": model})
		let pageView = findItem(editor, function(item){ return item.updatePages !== undefined && item.pagesModel !== undefined })
		verify(pageView)
		let spy = createTemporaryObject(spyComp, testCase, {"target": pageView})
		wait(100)

		return {"model": model, "editor": editor, "pageView": pageView, "spy": spy}
	}

	// Each field of the representation flips some page flags: the shown page was created again for every flip
	function test_representationRebuildsThePagesOnce(){
		let context = openEditor()
		context.spy.clear()

		context.model.copyFrom(createTemporaryObject(representationComp, testCase))
		wait(100)

		compare(context.spy.count, 1, "The shown page is created once for the arrived representation")
		verify(context.pageView.getIndexById("Members") >= 0, "The pages of an existing organization are listed")
	}

	function test_contractLinkWaitsForTheOrganization(){
		let context = openEditor()
		context.editor.contractsApiClient = createTemporaryObject(contractsClientComp, testCase)
		context.editor.contractToOpenId = "contract-id"
		compare(context.pageView.getIndexById("Contracts"), -1)

		context.model.copyFrom(createTemporaryObject(representationComp, testCase))
		tryVerify(function(){ return context.pageView.getPageById("Contracts") !== null })
		compare(context.pageView.currentIndex, context.pageView.getIndexById("Contracts"))
		compare(context.pageView.getPageById("Contracts").contractToOpenId, "contract-id")
	}

	// The proposals of the users are shown with the contracts when there is a client for them; an accepted one opens its draft
	function test_theProposalsOfTheUsersOpenTheAcceptedDraft(){
		let without = openEditor()
		without.editor.contractsApiClient = createTemporaryObject(contractsClientComp, testCase)
		without.model.copyFrom(createTemporaryObject(representationComp, testCase))
		tryVerify(function(){ return without.pageView.getIndexById("Contracts") >= 0 })
		compare(without.pageView.getIndexById("ContractProposals"), -1, "No proposals without their client")

		let context = openEditor()
		let contractsClient = createTemporaryObject(openingContractsClientComp, testCase)
		context.editor.contractsApiClient = contractsClient
		context.editor.proposalsApiClient = createTemporaryObject(proposalsClientComp, testCase)
		context.model.copyFrom(createTemporaryObject(representationComp, testCase))
		tryVerify(function(){ return context.pageView.getIndexById("ContractProposals") >= 0 })
		verify(context.pageView.getIndexById("ContractProposals") > context.pageView.getIndexById("Contracts"), "After all the contracts")

		context.pageView.activatePage(context.pageView.getIndexById("ContractProposals"))
		tryVerify(function(){ return context.pageView.getPageById("ContractProposals") !== null })
		let proposalsPage = context.pageView.getPageById("ContractProposals")
		compare(proposalsPage.tenantId, "tenant-id")
		verify(proposalsPage.canAnswer, "The creator answers")
		let handled = 0
		context.editor.contractOpenHandled.connect(function(){ handled++ })
		proposalsPage.contractCreated("draft-id")
		compare(context.pageView.currentIndex, context.pageView.getIndexById("Contracts"))
		tryVerify(function(){ return contractsClient.opened.length === 1 }, 3000, "The draft is opened")
		compare(contractsClient.opened[0].tenant, "tenant-id")
		compare(contractsClient.opened[0].contract, "draft-id")

		// The draft is not a link of the host: the host is not told it was opened
		contractsClient.opened[0].respond(null, "")
		compare(context.editor.__acceptedContractId, "")
		compare(context.pageView.getPageById("Contracts").contractToOpenId, "")
		compare(handled, 0)
	}

	// The partners start with the counterparties; one of them opens the contracts with it, "Show all" all of them again
	function test_theCounterpartiesOpenTheirContracts(){
		let context = openEditor()
		context.editor.contractsApiClient = createTemporaryObject(contractsClientComp, testCase)
		context.model.copyFrom(createTemporaryObject(representationComp, testCase))
		tryVerify(function(){ return context.pageView.getIndexById("Counterparties") >= 0 })
		verify(context.pageView.getIndexById("Counterparties") > context.pageView.getIndexById("PartnersGroup"))
		verify(context.pageView.getIndexById("Counterparties") < context.pageView.getIndexById("AddressBook"), "The first page of the partners")

		context.pageView.activatePage(context.pageView.getIndexById("Counterparties"))
		tryVerify(function(){ return context.pageView.getPageById("Counterparties") !== null })
		context.pageView.getPageById("Counterparties").contractsRequested("beta-id", "Beta")
		compare(context.pageView.currentIndex, context.pageView.getIndexById("Contracts"))
		tryVerify(function(){ return context.pageView.getPageById("Contracts") !== null })
		let contractsPage = context.pageView.getPageById("Contracts")
		compare(contractsPage.counterpartyId, "beta-id")
		compare(contractsPage.counterpartyName, "Beta")

		contractsPage.counterpartyFilterCleared()
		compare(contractsPage.counterpartyId, "")
		compare(context.editor.contractsCounterpartyName, "")
	}

	// A re-read after a notification brings the same organization: the page the user works in stays
	function test_sameRepresentationKeepsTheShownPage(){
		let context = openEditor()
		context.model.copyFrom(createTemporaryObject(representationComp, testCase))
		wait(100)
		// A page of its own: a group of the menu shows its first page
		let membersIndex = context.pageView.getIndexById("Members")
		context.pageView.currentIndex = membersIndex
		wait(100)
		context.spy.clear()

		context.model.copyFrom(createTemporaryObject(representationComp, testCase))
		// a field passes through empty while it is copied
		context.model.m_currentUserId = ""
		context.model.m_currentUserId = "user-id"
		wait(100)

		compare(context.pageView.currentIndex, membersIndex)
		compare(context.spy.count, 0, "No page is created again")
	}

	// The ownership passed on changes the list of the pages: the user stays on the page they are on
	function test_changedPagesKeepTheShownPage(){
		let context = openEditor()
		context.model.copyFrom(createTemporaryObject(representationComp, testCase))
		wait(100)
		context.pageView.activatePage(context.pageView.getIndexById("Members"))
		wait(50)
		context.spy.clear()

		context.model.m_ownerId = "other-id"
		tryVerify(function(){ return context.spy.count > 0 }, 3000, "The pages are built again")
		compare(context.pageView.currentIndex, context.pageView.getIndexById("Members"))
	}

	SignalSpy {
		id: organizationAccessSpy

		target: AuthorizationController
		signalName: "organizationAccessChanged"
	}

	// The open editors hear of changed rights once, not of the first reading and not of the same rights read again
	function test_changedRightsAreToldToTheOpenEditors(){
		let context = openEditor()
		organizationAccessSpy.clear()
		context.model.copyFrom(createTemporaryObject(representationComp, testCase))
		wait(100)
		context.model.copyFrom(createTemporaryObject(representationComp, testCase))
		wait(100)
		compare(organizationAccessSpy.count, 0)

		context.model.m_currentUserOrganizationPermissions = ["/OrganizationManagement/Contracts/Sign"]
		tryCompare(organizationAccessSpy, "count", 1)
	}

	// An existing organization in an editor hosted by a view continuing its header
	function openHostedEditor(){
		let context = openEditor()
		context.model.copyFrom(createTemporaryObject(representationComp, testCase))
		wait(100)
		context.host = createTemporaryObject(headerHostComp, testCase.parent)
		context.editor.documentManagerView = context.host
		return context
	}

	// Shows the section and opens a create editor in it
	function openPageEditor(context, pageId){
		context.pageView.activatePage(context.pageView.getIndexById(pageId))
		wait(50)
		let page = context.pageView.getPageById(pageId)
		verify(page, pageId + " is loaded")
		page.customEditorComponent = pageEditorComp
		page.openCreate()
		verify(page.editorOpen)
		return page
	}

	function test_hostShowsSectionAndEditor(){
		let context = openHostedEditor()
		compare(context.host.subHeaderNavigator, context.editor)
		compare(context.host.headers, ["section:Overview"])

		let page = openPageEditor(context, "Members")
		compare(context.host.headers.length, 2)
		compare(context.host.headers[0], "section:People")
		compare(context.host.headers[1], "editor:" + page.editorTitle)
		verify(context.editor.canNavigateBack())

		context.editor.navigateBack()
		verify(!page.editorOpen)
		compare(context.host.headers, ["section:People"])
		verify(!context.editor.canNavigateBack())
	}

	function test_pagesShowNoHeaderOfTheirOwnWhenHosted(){
		let context = openHostedEditor()
		let page = openPageEditor(context, "Members")

		compare(page.headerHost, context.editor)
	}

	// Another section keeps its editor; the header shows the editor of the section shown
	function test_sectionSwitchKeepsTheEditor(){
		let context = openHostedEditor()
		let page = openPageEditor(context, "Members")

		context.pageView.activatePage(0)
		compare(context.host.headers, ["section:Overview"])
		verify(page.editorOpen, "The editor of the hidden section stays")

		context.pageView.activatePage(context.pageView.getIndexById("Members"))
		compare(context.host.headers[1], "editor:" + page.editorTitle)
	}

	function test_organizationHeaderGoesToTheFirstSection(){
		let context = openHostedEditor()
		let page = openPageEditor(context, "Members")

		context.editor.navigateToHeader("tenant-document-id")

		verify(!page.editorOpen)
		// The first section is the overview of what waits for the organization
		compare(context.pageView.currentIndex, context.pageView.getIndexById("Overview"))
		compare(context.pageView.getIndexById("Overview"), 0)
	}

	// The menu has the eight sections of the design, in their order, each page under its section
	function test_theMenuHasTheSectionsOfTheDesign(){
		let context = openEditor()
		context.editor.apiClient = createTemporaryObject(tenantClientComp, testCase)
		context.editor.contractsApiClient = createTemporaryObject(contractsClientComp, testCase)
		context.editor.connectionsApiClient = createTemporaryObject(countingConnectionsClientComp, testCase)
		context.editor.proposalsApiClient = createTemporaryObject(countingProposalsClientComp, testCase)
		context.model.copyFrom(createTemporaryObject(representationComp, testCase))
		tryVerify(function(){ return context.pageView.getIndexById("Members") >= 0 })

		let sections = ["Overview", "OrganizationGroup", "Members", "AccessGroup", "PartnersGroup", "DocumentShares",
						"Contracts", "ContractsGroup", "CatalogsGroup"]
		let topLevel = []
		let parents = {}
		for (let i = 0; i < context.pageView.pagesModel.count; i++){
			let item = context.pageView.pagesModel.get(i)
			if (item.parentId === "")
				topLevel.push(item.id)
			else
				parents[item.id] = item.parentId
		}

		verify(topLevel.length <= 8, "No more than eight sections: " + topLevel.join(", "))
		let lastOrder = -1
		for (let j = 0; j < topLevel.length; j++){
			let order = sections.indexOf(topLevel[j])
			verify(order > lastOrder, "A section of the design, in its order: " + topLevel.join(", "))
			lastOrder = order
		}
		compare(topLevel[0], "Overview")
		compare(parents["General"], "OrganizationGroup")
		verify(topLevel.indexOf("Members") >= 0, "The members are a section of their own")
		let expectedParents = {"Discovery": "OrganizationGroup", "Roles": "AccessGroup", "Groups": "AccessGroup",
							   "Permissions": "AccessGroup", "ReceivedPermissions": "CatalogsGroup",
							   "AddressBook": "PartnersGroup", "Counterparties": "PartnersGroup", "ContractProposals": "ContractsGroup",
							   "ContractTypes": "CatalogsGroup", "PartyRoles": "CatalogsGroup"}
		for (let pageId in expectedParents){
			if (parents[pageId] !== undefined)
				compare(parents[pageId], expectedParents[pageId], pageId + " is under its section")
		}
	}

	// The overview shows the counts of the badges: it reads nothing of its own
	function test_theOverviewShowsTheCountsOfTheBadges(){
		let context = openEditor()
		let client = createTemporaryObject(tenantClientComp, testCase)
		let connections = createTemporaryObject(countingConnectionsClientComp, testCase)
		context.editor.apiClient = client
		context.editor.contractsApiClient = createTemporaryObject(contractsClientComp, testCase)
		context.editor.connectionsApiClient = connections
		context.model.copyFrom(createTemporaryObject(representationComp, testCase))
		tryVerify(function(){ return context.pageView.getIndexById("AddressBook") >= 0 && context.pageView.getIndexById("UserConnections") >= 0 })
		tryVerify(function(){ return countReads(client).length > 0 && connections.reads.length > 0 })

		let overview = context.pageView.getPageById("Overview")
		verify(overview, "The overview is shown first")
		compare(context.pageView.currentIndex, 0)
		verify(overview.shownPageIds.indexOf("AddressBook") >= 0)
		let readsBefore = countReads(client).length

		let partnerReads = countReads(client)
		partnerReads[partnerReads.length - 1].respond({entries: [], totalCount: 5, incomingRequestCount: 2}, "")
		connections.reads[connections.reads.length - 1].respond({"requests": [], "totalCount": 3}, "")
		compare(overview.partnerRequestCount, 2)
		compare(overview.userRequestCount, 3)
		compare(overview.waitingCount, 5)
		compare(countReads(client).length, readsBefore, "The overview reads no count of its own")

		overview.openPageRequested("AddressBook")
		compare(context.pageView.currentIndex, context.pageView.getIndexById("AddressBook"))
	}

	// A request answered by another administrator and a new one keep the count: the overview reads its rows all the same
	function test_theOverviewReadsItsRowsAfterEveryCount(){
		let context = openEditor()
		let client = createTemporaryObject(tenantClientComp, testCase)
		context.editor.apiClient = client
		context.model.copyFrom(createTemporaryObject(representationComp, testCase))
		tryVerify(function(){ return countReads(client).length > 0 })
		let counts = countReads(client)
		counts[counts.length - 1].respond({entries: [], totalCount: 1, incomingRequestCount: 1}, "")
		let rowReads = function(){ return client.reads.filter(function(read){ return read.request.count > 0 }).length }
		tryVerify(function(){ return rowReads() > 0 })
		wait(50)
		let rowsBefore = rowReads()
		let countsBefore = countReads(client).length

		client.subscriptionConnectionCodesChanged({"notificationType": "ConnectionRequestReceived"})
		tryVerify(function(){ return countReads(client).length === countsBefore + 1 }, 3000)
		counts = countReads(client)
		counts[counts.length - 1].respond({entries: [], totalCount: 1, incomingRequestCount: 1}, "")
		tryVerify(function(){ return rowReads() === rowsBefore + 1 }, 3000, "The rows are read for the same count")
	}

	// The menu built anew forgets the counts: a late answer of a count asked before it is dropped
	function test_aRebuiltMenuForgetsTheCounts(){
		let context = openEditor()
		let client = createTemporaryObject(tenantClientComp, testCase)
		context.editor.apiClient = client
		context.model.copyFrom(createTemporaryObject(representationComp, testCase))
		tryVerify(function(){ return countReads(client).length > 0 })
		let counts = countReads(client)
		counts[counts.length - 1].respond({entries: [], totalCount: 2, incomingRequestCount: 2}, "")
		compare(context.editor.partnerRequestCount, 2)
		context.editor.updateAddressBookBadge()
		counts = countReads(client)
		let late = counts[counts.length - 1]

		// A new organization has no address book
		context.model.m_id = ""
		tryVerify(function(){ return context.pageView.getIndexById("AddressBook") < 0 }, 3000)
		compare(context.editor.partnerRequestCount, -1)
		late.respond({entries: [], totalCount: 7, incomingRequestCount: 7}, "")
		compare(context.editor.partnerRequestCount, -1)
	}

	function test_theErrorsOfACatalogAreToldOverItsEditor_data(){
		return [
			{"tag": "ContractTypes", "command": "SaveContractType"},
			{"tag": "PartyRoles", "command": "SavePartyRole"}
		]
	}

	// The editor of a catalog hides the sections: a refused saving is told all the same
	function test_theErrorsOfACatalogAreToldOverItsEditor(data){
		createTemporaryObject(dialogViewComp, testCase.parent)
		let context = openHostedEditor()
		let client = createTemporaryObject(catalogsClientComp, testCase)
		context.editor.contractsApiClient = client
		context.pageView.updatePages()
		context.pageView.activatePage(context.pageView.getIndexById(data.tag))
		tryVerify(function(){ return !!context.pageView.getPageById(data.tag) })
		let page = context.pageView.getPageById(data.tag)
		page.openCreate()
		verify(page.editorOpen)
		verify(!page.visible, "The editor is shown over the sections")

		let container = createTemporaryObject(popupContainerComp, testCase)
		let previous = PopupManager.popupContainer
		PopupManager.registerPopupContainer(container)
		client.commandFailed(data.command, "The name is taken")
		client.commandFailed("SetDirectoryProfile", "Of another page")
		PopupManager.registerPopupContainer(previous)
		compare(container.messages, [["error", "The name is taken"]])
	}

	// A new role stays open after saving: the roles are read again, or the next Save would create it once more
	function test_aSavedRoleIsReadUnderItsEditor(){
		createTemporaryObject(dialogViewComp, testCase.parent)
		let context = openHostedEditor()
		let client = createTemporaryObject(catalogsClientComp, testCase)
		context.editor.contractsApiClient = client
		context.pageView.updatePages()
		context.pageView.activatePage(context.pageView.getIndexById("PartyRoles"))
		tryVerify(function(){ return !!context.pageView.getPageById("PartyRoles") })
		let page = context.pageView.getPageById("PartyRoles")
		page.openCreate()
		wait(50)
		verify(!page.visible)
		let readsBefore = client.roleReads
		client.catalogItemSaved("PartyRoles", "r1")
		compare(client.roleReads, readsBefore + 1)
	}

	// Save pressed again before the roles are read again changes the created role; the read role keeps the later changes
	function test_aNewRoleIsCreatedOnce(){
		createTemporaryObject(dialogViewComp, testCase.parent)
		let client = createTemporaryObject(catalogsClientComp, testCase)
		client.partyRoles = [{"roleId": "other", "name": "Other", "ownerTenantId": "me", "isPartyRole": true, "isLinkRole": true}]
		let host = createTemporaryObject(dialogHostComp, testCase.parent)
		let dialog = host.open(partyRoleDialogComp, {"itemId": "", "tenantId": "me", "contractsApiClient": client, "canEdit": true})
		tryVerify(function(){ return dialog.contentItem !== null && dialog.contentItem.form !== undefined })
		let form = dialog.contentItem.form
		let nameInput = null
		tryVerify(function(){
			nameInput = findItem(form, function(item){ return item.objectName === "PartyRoleNameInput" })
			return nameInput !== null
		})

		nameInput.text = "Carrier"
		dialog.finished(Enums.save)
		compare(client.savedRoles.length, 1)
		compare(client.savedRoles[0].roleId, "")

		client.catalogRequestFinished(client.requestIds[0], "r1", "")
		compare(dialog.itemId, "r1")

		nameInput.text = "Carrier by sea"
		dialog.finished(Enums.save)
		compare(client.savedRoles.length, 2)
		compare(client.savedRoles[1].roleId, "r1", "The created role is changed, no second one is created")
		client.catalogRequestFinished(client.requestIds[1], "r1", "")

		// An answer of the catalog asked before the role was created comes late
		nameInput.text = "Carrier by rail"
		client.partyRoles = client.partyRoles.slice()
		client.partyRolesReceived()
		compare(nameInput.text, "Carrier by rail", "The form is not filled as for a new role")
		dialog.finished(Enums.save)
		compare(client.savedRoles.length, 3)
		compare(client.savedRoles[2].roleId, "r1")
		client.catalogRequestFinished(client.requestIds[2], "r1", "")

		nameInput.text = "Carrier by air"
		client.partyRoles = client.partyRoles.concat([{"roleId": "r1", "name": "Carrier by sea", "ownerTenantId": "me", "isPartyRole": true, "isLinkRole": true}])
		client.partyRolesReceived()
		compare(nameInput.text, "Carrier by air", "The read role keeps the changes of the form")
		dialog.finished(Enums.save)
		compare(client.savedRoles[3].roleId, "r1")
		compare(client.savedRoles[3].name, "Carrier by air")
	}

	// The role A is sent and its editor closed; the editor of B takes only the answer to its own saving
	function test_anEditorTakesOnlyTheAnswerToItsOwnSaving(){
		createTemporaryObject(dialogViewComp, testCase.parent)
		let client = createTemporaryObject(catalogsClientComp, testCase)
		let host = createTemporaryObject(dialogHostComp, testCase.parent)
		let openNewRole = function(name){
			let dialog = host.open(partyRoleDialogComp, {"itemId": "", "tenantId": "me", "contractsApiClient": client, "canEdit": true})
			let nameInput = null
			tryVerify(function(){
				nameInput = findItem(dialog, function(item){ return item.objectName === "PartyRoleNameInput" })
				return nameInput !== null
			})
			nameInput.text = name
			return dialog
		}
		openNewRole("A").finished(Enums.save)
		host.close()
		let dialog = openNewRole("B")
		dialog.finished(Enums.save)
		compare(client.requestIds.length, 2)
		verify(client.requestIds[0] !== client.requestIds[1])

		client.catalogItemSaved("PartyRoles", "r1")
		client.catalogRequestFinished(client.requestIds[0], "r1", "")
		compare(dialog.itemId, "", "The role A is not the one edited")
		dialog.finished(Enums.save)
		compare(client.savedRoles.length, 2, "B is still being saved")

		client.catalogItemSaved("PartyRoles", "r2")
		client.catalogRequestFinished(client.requestIds[1], "r2", "")
		compare(dialog.itemId, "r2")
		dialog.finished(Enums.save)
		compare(client.savedRoles[2].roleId, "r2", "B is changed, A stays")
		compare(client.savedRoles[2].name, "B")

		// A refused saving keeps the role and lets it be saved again
		client.catalogRequestFinished(client.requestIds[2], "", "No right")
		compare(dialog.itemId, "r2")
		dialog.finished(Enums.save)
		compare(client.savedRoles.length, 4)
	}

	// The editor of a type closes once its own type is saved: closed by another answer it would lose a refused form
	function test_theTypeEditorWaitsForItsOwnAnswer(){
		createTemporaryObject(dialogViewComp, testCase.parent)
		let client = createTemporaryObject(catalogsClientComp, testCase)
		client.contractTypes = [{"typeId": "t2", "name": "Supply", "isSystem": false, "ownerTenantId": "me", "linkScheme": "Mesh", "roleSlots": []}]
		let host = createTemporaryObject(dialogHostComp, testCase.parent)
		let dialog = host.open(contractTypeDialogComp, {"itemId": "t2", "tenantId": "me", "contractsApiClient": client, "canEdit": true})
		tryVerify(function(){ return dialog.contentItem !== null && dialog.contentItem.form !== undefined })
		dialog.finished(Enums.save)
		compare(client.savedTypes.length, 1)

		client.catalogItemSaved("ContractTypes", "t1")
		client.catalogRequestFinished(client.requestIds[0] + 100, "t1", "")
		verify(host.isOpen)
		client.catalogRequestFinished(client.requestIds[0], "", "The name is taken")
		verify(host.isOpen, "A refused type stays in its form")
		dialog.finished(Enums.save)
		compare(client.savedTypes.length, 2)
		client.catalogRequestFinished(client.requestIds[1], "t2", "")
		verify(!host.isOpen)
	}

	// The list of the types asked before the editor was opened comes while the form is filled in
	function test_theTypesReadAgainKeepTheForm_data(){
		return [{"tag": "new", "itemId": ""}, {"tag": "stored", "itemId": "t2"}]
	}

	function test_theTypesReadAgainKeepTheForm(data){
		createTemporaryObject(dialogViewComp, testCase.parent)
		let client = createTemporaryObject(catalogsClientComp, testCase)
		let types = function(){
			return [{"typeId": "t2", "name": "Supply", "isSystem": false, "ownerTenantId": "me", "linkScheme": "Mesh", "roleSlots": []}]
		}
		client.contractTypes = types()
		let host = createTemporaryObject(dialogHostComp, testCase.parent)
		let dialog = host.open(contractTypeDialogComp, {"itemId": data.itemId, "tenantId": "me", "contractsApiClient": client, "canEdit": true})
		tryVerify(function(){ return dialog.contentItem !== null && dialog.contentItem.form !== undefined })
		let form = dialog.contentItem.form
		form.setSlot("Buyer", 1, 0)

		client.contractTypes = types()
		client.contractTypesReceived()
		compare(form.roleSlots.length, 1, "The changes of the form stay")
		compare(form.typeData.typeId, data.itemId)
	}

	// Leaving the organization closes the editors of all sections, each shown while it is closed
	function test_leaveClosesTheEditorsOfAllSections(){
		let context = openHostedEditor()
		let members = openPageEditor(context, "Members")
		let roles = openPageEditor(context, "Roles")
		context.pageView.activatePage(0)
		let shown = []
		members.editorOpenChanged.connect(function(){ shown.push("Members:" + context.pageView.currentIndex) })
		roles.editorOpenChanged.connect(function(){ shown.push("Roles:" + context.pageView.currentIndex) })
		let answers = []

		context.editor.requestLeave(function(left){
			answers.push(left)
		})

		compare(answers, [true])
		verify(!members.editorOpen)
		verify(!roles.editorOpen)
		compare(shown, ["Members:" + context.pageView.getIndexById("Members"), "Roles:" + context.pageView.getIndexById("Roles")])
	}

	// The pages are not rebuilt under an open editor: that would drop its changes
	function test_rebuildWaitsForTheOpenEditor(){
		let context = openHostedEditor()
		let page = openPageEditor(context, "Members")

		// the organization becomes a new one: its pages change
		context.model.m_id = ""
		wait(200)
		compare(context.pageView.getPageById("Members"), page, "The page with the editor stays")

		page.requestCloseEditor(function(closed){})
		tryVerify(function(){ return context.pageView.getIndexById("Members") < 0 }, 3000, "Rebuilt once the editor is closed")
	}

	function countReads(client){
		return client.reads.filter(function(read){ return read.request.count === 0 })
	}

	function badgeOf(pageView, pageId){
		return pageView.pagesModel.get(pageView.getIndexById(pageId)).badge || ""
	}

	// The requests and the proposals of the users that wait for the organization are counted on their pages
	function test_theRequestsOfTheUsersAreCountedOnTheirPages(){
		let context = openEditor()
		let connections = createTemporaryObject(countingConnectionsClientComp, testCase)
		let proposals = createTemporaryObject(countingProposalsClientComp, testCase)
		context.editor.contractsApiClient = createTemporaryObject(contractsClientComp, testCase)
		context.editor.connectionsApiClient = connections
		context.editor.proposalsApiClient = proposals
		context.model.copyFrom(createTemporaryObject(representationComp, testCase))
		tryVerify(function(){ return context.pageView.getIndexById("UserConnections") >= 0 && context.pageView.getIndexById("ContractProposals") >= 0 })
		tryVerify(function(){ return connections.reads.length > 0 && proposals.reads.length > 0 })

		let request = connections.reads[connections.reads.length - 1]
		compare(request.tenant, "tenant-id")
		compare(request.request, {"toAnswerOnly": true, "offset": 0, "count": 0})
		request.respond({"requests": [], "totalCount": 3}, "")
		compare(badgeOf(context.pageView, "UserConnections"), "3")

		let proposal = proposals.reads[proposals.reads.length - 1]
		compare(proposal.request, {"pendingOnly": true, "offset": 0, "count": 0})
		proposal.respond({"proposals": [], "totalCount": 2}, "")
		compare(badgeOf(context.pageView, "ContractProposals"), "2")

		// The page read its list again, after an answer: the count is read again, an older one is dropped
		let readsBefore = connections.reads.length
		context.editor.updateRequestBadges()
		context.editor.updateRequestBadges()
		compare(connections.reads.length, readsBefore + 2)
		connections.reads[readsBefore + 1].respond({"requests": [], "totalCount": 0}, "")
		connections.reads[readsBefore].respond({"requests": [], "totalCount": 9}, "")
		compare(badgeOf(context.pageView, "UserConnections"), "")
	}

	// The address book shows how many requests wait for an answer; the server counts them, a burst of notifications counts once
	function test_theAddressBookBadgeCountsTheWaitingRequests(){
		let context = openEditor()
		let client = createTemporaryObject(tenantClientComp, testCase)
		context.editor.apiClient = client
		context.model.copyFrom(createTemporaryObject(representationComp, testCase))
		tryVerify(function(){ return context.pageView.getIndexById("AddressBook") >= 0 })
		tryVerify(function(){ return countReads(client).length > 0 })

		let first = countReads(client)
		compare(first[first.length - 1].tenant, "tenant-id")
		compare(first[first.length - 1].request.offset, 0)
		first[first.length - 1].respond({entries: [], totalCount: 5, incomingRequestCount: 2}, "")
		compare(badgeOf(context.pageView, "AddressBook"), "2")

		let readsBefore = countReads(client).length
		client.subscriptionConnectionCodesChanged({"notificationType": "ConnectionRequestReceived"})
		client.subscriptionConnectionCodesChanged({"notificationType": "ConnectionRequestApproved"})
		client.connectionRequestRejected()
		tryVerify(function(){ return countReads(client).length > readsBefore }, 3000)
		wait(300)
		compare(countReads(client).length, readsBefore + 1)

		// The answer of an older count is dropped
		client.subscriptionsResumed()
		tryVerify(function(){ return countReads(client).length === readsBefore + 2 }, 3000)
		let reads = countReads(client)
		reads[reads.length - 1].respond({entries: [], totalCount: 0, incomingRequestCount: 0}, "")
		reads[reads.length - 2].respond({entries: [], totalCount: 9, incomingRequestCount: 7}, "")
		compare(badgeOf(context.pageView, "AddressBook"), "")
	}
}
