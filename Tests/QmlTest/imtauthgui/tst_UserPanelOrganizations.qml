import QtQuick 2.12
import QtTest 1.12
import Acf 1.0
import imtcontrols 1.0
import imtgui 1.0
import imtauthgui 1.0
import imtqmltest 1.0

TestCase {
	id: testCase

	name: "UserPanelOrganizations"
	when: windowShown

	Component {
		id: panelComp

		UserPanel {
			width: 300
			height: 60
		}
	}

	Component {
		id: switcherComp
		WorkspaceSwitcher {
			width: Style.menuPanelRailWidth
		}
	}

	Component {
		id: choiceComp
		OrganizationChoiceDialog {}
	}

	// The sign-in page with the client an application gives it (ThumbnailDecorator)
	Component {
		id: signInPageComp

		AuthorizationPage {
			width: 600
			height: 700
			profileApiClient: profileApiClient

			GqlBasedProfileApiClient {
				id: profileApiClient
			}
		}
	}

	Component {
		id: popupDecoratorComp
		PopupDecorator {}
	}

	// The rail the panel sits in: the account row shows its texts only there
	Component {
		id: railComp

		Item {
			id: rail

			width: 300
			height: 60

			// The pages of the rail, as the menu panel lists them
			property var pageIds: ["Search", "Tenants"]
			property var model: QtObject {
				function getItemsCount(){ return rail.pageIds.length }
				function getData(key, index){ return rail.pageIds[index] }
			}

			function showHint(text, y){}
			function hideHint(){}
		}
	}

	property bool previousTenantsEnabled: false
	property string previousUserId: ""
	property string previousTenantId: ""
	property string previousTenantName: ""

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

	property var previousDialogDecorator: null
	property var previousButtonDecorator: null
	property var previousPopupDecorator: null

	function init(){
		previousPopupDecorator = Style.popupDecorator
		Style.popupDecorator = popupDecoratorComp
		previousDialogDecorator = Style.dialogDecorator
		previousButtonDecorator = Style.buttonDecorator
		Style.dialogDecorator = dialogDecoratorComp
		Style.buttonDecorator = buttonDecoratorComp
		// The dialogs are shown by a manager view, as in the application
		createTemporaryObject(dialogViewComp, testCase.parent)
		GqlTestTransport.reset()
		previousTenantsEnabled = ApplicationInfoProvider.tenantsEnabled
		previousUserId = AuthorizationController.userTokenProvider.userId
		previousTenantId = AuthorizationController.currentTenantId
		previousTenantName = AuthorizationController.currentTenantName

		ApplicationInfoProvider.tenantsEnabled = true
		AuthorizationController.userTokenProvider.userId = "user-id"
		AuthorizationController.currentTenantId = "tenant-id"
		AuthorizationController.currentTenantName = "Old name"
	}

	function cleanup(){
		closeDialogs()
		ApplicationInfoProvider.tenantsEnabled = previousTenantsEnabled
		AuthorizationController.userTokenProvider.userId = previousUserId
		AuthorizationController.currentTenantId = previousTenantId
		AuthorizationController.currentTenantName = previousTenantName
		Style.popupDecorator = previousPopupDecorator
		Style.dialogDecorator = previousDialogDecorator
		Style.buttonDecorator = previousButtonDecorator
	}

	function requestCount(commandId){
		return GqlTestTransport.requestedCommands().filter(function(command){ return command === commandId }).length
	}

	// Reasons that come together, like a login that selects an organization, read the organizations once
	function test_aBurstOfReasonsReadsTheOrganizationsOnce(){
		let panel = createTemporaryObject(panelComp, testCase)
		wait(300)
		GqlTestTransport.reset()

		AuthorizationController.notifyOrganizationsChanged()
		AuthorizationController.notifyOrganizationsChanged()
		AuthorizationController.tenantMembershipRemoved("other-id", "user-id")

		tryCompare(testCase, "organizationsRequestCount", 1, 3000)
		wait(300)
		compare(requestCount("GetUserOrganizations"), 1)
	}

	property int organizationsRequestCount: 0

	Timer {
		interval: 20
		repeat: true
		running: true
		onTriggered: testCase.organizationsRequestCount = testCase.requestCount("GetUserOrganizations")
	}

	// A contract of the user gives it the organization of the contract as a space, or takes it: the spaces are read again
	// when the contract of the user changes and when the user answers it
	function test_aContractOfTheUserReadsTheSpacesAgain(){
		let panel = createTemporaryObject(panelComp, testCase)
		panel.__ensurePersonalClients()
		wait(300)
		GqlTestTransport.reset()
		testCase.organizationsRequestCount = 0

		Events.sendEvent("NotificationsReceived", [{"typeId": "imtauth.ContractTerminated", "subjectTypeId": "UserContract", "subjectId": "c1"}])
		tryCompare(testCase, "organizationsRequestCount", 1, 3000, "A change of a contract of the user reads the spaces")

		GqlTestTransport.reset()
		testCase.organizationsRequestCount = 0
		GqlTestTransport.queueResponse("AnswerMyContract", JSON.stringify({"data": {"AnswerMyContract": {"revision": 1}}}))
		let answered = false
		panel.personalContractsApiClient.answerMyContract("c1", 1, true, "", function(result, errorText){ answered = result !== null })
		tryVerify(function(){ return answered }, 3000)
		tryCompare(testCase, "organizationsRequestCount", 1, 3000, "An answer of the user reads the spaces")
		wait(300)
		compare(requestCount("GetUserOrganizations"), 1)
	}

	// A renamed current organization shows its new name in the panel
	function test_theCurrentOrganizationTakesItsNewName(){
		let panel = createTemporaryObject(panelComp, testCase)
		wait(300)
		GqlTestTransport.reset()

		GqlTestTransport.queueResponse("GetUserOrganizations", JSON.stringify({"data": {"GetUserOrganizations": {"organizations": [
			{"id": "tenant-id", "name": "New name", "isActive": true, "isOwner": true, "role": "Owner", "isDelegated": false}]}}}))

		AuthorizationController.notifyOrganizationsChanged()

		tryCompare(AuthorizationController, "currentTenantName", "New name", 3000)
	}

	// The icons the server lists show in the panel, in the space menu and in the switcher; without one the initials stay
	function test_theOrganizationsShowTheirIcons(){
		let panel = createTemporaryObject(panelComp, testCase.parent, {"menuPanelRef": createTemporaryObject(railComp, testCase.parent)})
		let switcher = createTemporaryObject(switcherComp, testCase.parent, {"userPanel": panel})
		wait(300)
		GqlTestTransport.reset()

		GqlTestTransport.queueResponse("GetUserOrganizations", JSON.stringify({"data": {"GetUserOrganizations": {"organizations": [
			{"id": "tenant-id", "name": "Old name", "isActive": true, "isOwner": true, "role": "Owner", "isDelegated": false, "icon": "aWNvbg=="},
			{"id": "other-id", "name": "Other", "isActive": true, "isOwner": true, "role": "Owner", "isDelegated": false}]}}}))
		AuthorizationController.notifyOrganizationsChanged()
		tryCompare(panel, "currentSpaceIcon", "aWNvbg==", 3000)
		compare(switcher.spaceIcon, "aWNvbg==")
		compare(findChild(switcher, "OrganizationIcon").source, "data:image/png;base64,aWNvbg==")

		compare(panel.__organizationsList.map(function(organization){ return organization.icon }), ["aWNvbg==", ""])
		panel.openMenu()
		compare(menuRow("SwitchSpace").spaceIcon, "aWNvbg==")
		compare(menuRow("Logout").spaceIcon, "")
		closeDialogs()

		AuthorizationController.currentTenantId = ""
		compare(panel.currentSpaceIcon, "", "The personal space has no icon")
	}

	// The pending invitations of the user, answered as the server does, reach the panel: the menu lists them and the account shows a mark
	function test_thePendingInvitationsReachThePanel(){
		let panel = createTemporaryObject(panelComp, testCase.parent, {"menuPanelRef": createTemporaryObject(railComp, testCase.parent)})
		wait(300)
		GqlTestTransport.reset()
		let previousToken = AuthorizationController.userTokenProvider.accessToken
		AuthorizationController.userTokenProvider.accessToken = "access-token"
		GqlTestTransport.queueResponse("GetMyTenantInvitations", JSON.stringify({"data": {"GetMyTenantInvitations": {"__typename": "GetMyTenantInvitationsPayload", "invitations": [
			{"__typename": "TenantInvitationData", "acceptedAt": "", "createdAt": "2026-11-23T15:26:06.528Z", "expiresAt": "2026-11-30T15:26:06.528Z", "id": "invitation-id",
				"invitedByUserId": "su-id", "lastSentAt": "2026-11-23T15:26:06.528Z", "rejectedAt": "", "revokedAt": "", "status": "Pending",
				"tenantId": "other-tenant-id", "tenantName": "IronBit", "userId": "user-id"}]}}}))

		AuthorizationController.refreshPendingInvitations()
		tryCompare(AuthorizationController, "pendingInvitationsCount", 1, 3000)
		AuthorizationController.userTokenProvider.accessToken = previousToken

		let request = GqlTestTransport.requests().filter(function(r){ return r.commandId === "GetMyTenantInvitations" })[0]
		verify(request.body.indexOf("Pending") >= 0, "Only the pending invitations are asked: " + request.body)
		compare(AuthorizationController.pendingInvitations[0].tenantName, "IronBit")

		// Without opening the menu: the count before the gear, as a page of the rail shows its badge
		let count = findChild(panel, "InvitationCount")
		let dot = findChild(panel, "InvitationDot")
		verify(count && count.visible, "The account row shows the count")
		verify(!dot.visible, "The open rail shows no dot")
		compare(count.children[0].text, "1")

		// Folded, the rail has no room for the count: a dot on the avatar
		panel.collapsed = true
		verify(dot.visible, "The folded rail shows the dot")
		verify(!count.visible)
		panel.collapsed = false

		panel.openSpaces(panel, null)
		let menu = ModalDialogManager.topItem
		compare(menuRow("Invitations").detail, "1")
		compare(menuRow("invitation-id"), null)
		menu.choose("Invitations", -1)
		compare(menuRow("invitation-id").name, "IronBit")
		menu.choose("BackToSpaces", -1)
		verify(menuRow("NoOrganization") !== null)
		menu.choose("Invitations", -1)
		AuthorizationController.__updatePendingInvitations(null)
		verify(menuRow("NoOrganization") !== null)
		compare(menuRow("Invitations"), null)
		closeDialogs()
		verify(!count.visible && !dot.visible, "Answered invitations leave no mark")
	}

	// The menu reads the invitations when it opens: a missed notification hides none
	function test_theMenuReadsTheInvitationsWhenItOpens(){
		let panel = createTemporaryObject(panelComp, testCase)
		wait(300)
		let previousToken = AuthorizationController.userTokenProvider.accessToken
		AuthorizationController.userTokenProvider.accessToken = "access-token"
		GqlTestTransport.reset()

		panel.openMenu()
		let count = requestCount("GetMyTenantInvitations")
		AuthorizationController.userTokenProvider.accessToken = previousToken
		while (ModalDialogManager.count > 0)
			ModalDialogManager.closeDialog()

		compare(count, 1)
	}

	// The organizations of the user as the panel keeps them; the current one first
	function organizations(scope){
		return [{"id": "tenant-id", "name": "Old name", "role": "", "scope": scope, "isDelegated": scope === "Delegated", "isActive": true},
				{"id": "other-id", "name": "Other", "role": "", "scope": "Owner", "isDelegated": false, "isActive": true}]
	}

	// The organizations as the server listed them: the current one, if there, is the one the menu knows
	function useOrganizations(panel, list){
		panel.__organizationsList = list
		let current = list.filter(function(organization){ return organization.id === AuthorizationController.currentTenantId })
		panel.__currentOrganization = current.length > 0 ? current[0] : null
	}

	function closeDialogs(){
		while (ModalDialogManager.count > 0)
			ModalDialogManager.closeDialog()
		// A switch asked by a test is not answered: the next one is not queued behind it
		AuthorizationController.__tenantSwitchInProgress = false
	}

	function openedEditor(){
		tryVerify(function(){ return ModalDialogManager.topItem !== null && ModalDialogManager.topItem.objectName === "OrganizationEditorDialog" }, 3000,
				  "The editor of the organization opens")
		return ModalDialogManager.topItem
	}

	function lastOrganizationsInput(){
		let requests = GqlTestTransport.requests().filter(function(request){ return request.commandId === "GetUserOrganizations" })
		verify(requests.length > 0, "The organizations are read")
		return GqlTestTransport.parseRequest(requests[requests.length - 1].body).params.input
	}

	function organizationsAnswer(list, totalCount){
		let organizations = list.map(function(organization){
			return {"id": organization.id, "name": organization.name, "isActive": true, "isOwner": organization.role === "Owner",
				"role": organization.role, "isDelegated": organization.role === "Delegated Member"}
		})
		return JSON.stringify({"data": {"GetUserOrganizations": {"organizations": organizations, "totalCount": totalCount}}})
	}

	// The panel reads a page, the current organization first; the others are found by name on the server
	function test_theOrganizationsAreReadAPageAtATime(){
		let panel = createTemporaryObject(panelComp, testCase)
		wait(300)
		GqlTestTransport.reset()
		GqlTestTransport.queueResponse("GetUserOrganizations", organizationsAnswer([
			{"id": "tenant-id", "name": "Old name", "role": "Member"}, {"id": "other-id", "name": "Other", "role": "Owner"}], 30))

		AuthorizationController.notifyOrganizationsChanged()
		tryVerify(function(){ return panel.__organizationsList.length === 2 }, 3000)

		let input = lastOrganizationsInput()
		compare(input.count, panel.organizationsPageSize)
		verify(panel.organizationsPageSize > 0 && panel.organizationsPageSize < 1000, "A page, not everything")
		compare(input.currentTenantId, "tenant-id")
		verify(!input.text, "No search without a filter")

		compare(panel.__organizationsTotalCount, 30)
		verify(panel.__hasOrganizationFilter, "More than the menu shows: the filter is offered")
		compare(panel.currentRelationScope(), "Member")

		// A short list needs no filter
		GqlTestTransport.queueResponse("GetUserOrganizations", organizationsAnswer([{"id": "tenant-id", "name": "Old name", "role": "Owner"}], 1))
		AuthorizationController.notifyOrganizationsChanged()
		tryCompare(panel, "__organizationsTotalCount", 1, 3000)
		verify(!panel.__hasOrganizationFilter)
		compare(panel.currentRelationScope(), "Owner")

		// Not among them any more: the user is not in it
		GqlTestTransport.queueResponse("GetUserOrganizations", organizationsAnswer([{"id": "other-id", "name": "Other", "role": "Owner"}], 1))
		AuthorizationController.notifyOrganizationsChanged()
		tryVerify(function(){ return panel.__currentOrganization === null }, 3000)
		compare(panel.currentRelationScope(), "")
	}

	// The filter asks the server; the current organization stays known while another one is searched
	function test_theFilterAsksTheServer(){
		let panel = createTemporaryObject(panelComp, testCase)
		wait(300)
		GqlTestTransport.reset()
		useOrganizations(panel, organizations("Member"))
		panel.__organizationsTotalCount = 30

		GqlTestTransport.queueResponse("GetUserOrganizations", organizationsAnswer([{"id": "found-id", "name": "Found", "role": "Owner"}], 1))
		panel.searchOrganizations("Fou")
		tryVerify(function(){ return panel.__organizationsList.length === 1 }, 3000)

		let input = lastOrganizationsInput()
		compare(input.text, "Fou")
		compare(input.count, panel.organizationsPageSize)
		compare(panel.__organizationsList[0].id, "found-id")
		verify(panel.__hasOrganizationFilter, "The filter stays while it is used")
		compare(panel.currentRelationScope(), "Member", "The current organization is not forgotten by a search")
		compare(requestCount("GetMyTenantInvitations"), 0, "A search reads only the organizations")

		// The same text asks nothing again
		panel.searchOrganizations("Fou")
		wait(200)
		compare(requestCount("GetUserOrganizations"), 1)

		// The menu opens on the first organizations, not on the last search
		GqlTestTransport.queueResponse("GetUserOrganizations", organizationsAnswer([
			{"id": "tenant-id", "name": "Old name", "role": "Member"}, {"id": "other-id", "name": "Other", "role": "Owner"}], 30))
		panel.openMenu()
		compare(panel.organizationFilter, "")
		tryVerify(function(){ return panel.__organizationsList.length === 2 }, 3000)
		verify(!lastOrganizationsInput().text)
		closeDialogs()
	}

	// Not every change of the spaces is told to the user (permissions taken back from the users of a contract):
	// the menu and the list of the spaces read the organizations whenever they open, and drop the one no longer open
	function test_theSpacesAreReadWhenShown_data(){
		return [{"tag": "menu", "spaces": false}, {"tag": "spaces", "spaces": true}]
	}

	function test_theSpacesAreReadWhenShown(data){
		AuthorizationController.currentTenantId = ""
		let panel = createTemporaryObject(panelComp, testCase)
		wait(300)
		GqlTestTransport.reset()
		panel.__organizationsList = [{"id": "gamma-id", "name": "Gamma", "role": "Delegated", "scope": "Delegated", "isDelegated": true}]

		GqlTestTransport.queueResponse("GetUserOrganizations", organizationsAnswer([], 0))
		if (data.spaces)
			panel.openSpaces(panel, null)
		else
			panel.openMenu()

		compare(requestCount("GetUserOrganizations"), 1, "The organizations are read when the spaces are shown")
		verify(!lastOrganizationsInput().text)
		tryVerify(function(){ return panel.__organizationsList.length === 0 }, 3000, "The organization no longer open is not offered")
		closeDialogs()
	}

	// An answer to a search the user has already left is not shown
	function test_anOldSearchIsNotShown(){
		let panel = createTemporaryObject(panelComp, testCase)
		wait(300)
		GqlTestTransport.reset()
		useOrganizations(panel, organizations("Member"))

		GqlTestTransport.queueResponse("GetUserOrganizations", organizationsAnswer([{"id": "found-id", "name": "Found", "role": "Owner"}], 1))
		panel.searchOrganizations("Fou")
		panel.organizationFilter = "Changed"
		wait(300)
		compare(panel.__organizationsList.length, 2, "The answer to the old text is dropped")
	}

	// The current organization is edited by the ones in it; a delegated member only works in it, the personal space has none
	function test_theCurrentOrganizationIsEditedFromThePanel(){
		let panel = createTemporaryObject(panelComp, testCase)
		useOrganizations(panel, organizations("Member"))
		compare(panel.currentRelationScope(), "Member")
		verify(panel.canEditCurrentOrganization())

		useOrganizations(panel, organizations("Delegated"))
		verify(!panel.canEditCurrentOrganization())
		panel.openOrganizationEditor("", "")
		compare(ModalDialogManager.count, 0, "Nothing opens for a delegated member")

		// Not read yet: the server decides
		useOrganizations(panel, [])
		verify(panel.canEditCurrentOrganization())

		AuthorizationController.currentTenantId = ""
		verify(!panel.canEditCurrentOrganization())

		AuthorizationController.currentTenantId = "tenant-id"
		ApplicationInfoProvider.tenantsEnabled = false
		verify(!panel.canEditCurrentOrganization(), "Without organizations there is nothing to edit")
	}

	// "Profile" opens the account of the user, on the page asked for
	function test_theProfileOpens(){
		let panel = createTemporaryObject(panelComp, testCase)
		panel.openProfile("AccessTokens")
		tryVerify(function(){ return ModalDialogManager.topItem !== null && ModalDialogManager.topItem.objectName === "ProfileDialog" }, 3000,
				  "The profile opens")
		compare(ModalDialogManager.topItem.initialPageId, "AccessTokens")
		closeDialogs()

		panel.openProfile("")
		tryVerify(function(){ return ModalDialogManager.topItem !== null && ModalDialogManager.topItem.objectName === "ProfileDialog" }, 3000)
		compare(ModalDialogManager.topItem.initialPageId, "")
		closeDialogs()
	}

	// The actions of the menu, by their commands
	function menuActions(){
		let menu = ModalDialogManager.topItem
		let ids = []
		for (let i = 0; i < menu.model.count; i++) {
			if (menu.model.get(i).itemType === "action")
				ids.push(menu.model.get(i).id)
		}
		return ids
	}

	function menuRow(commandId){
		let menu = ModalDialogManager.topItem
		for (let i = 0; i < menu.model.count; i++) {
			if (menu.model.get(i).id === commandId)
				return menu.model.get(i)
		}
		return null
	}

	// The menu shows the account and the space the user works in with its settings; the spaces to switch to come on demand
	function test_theMenuOffersTheSettingsOfTheSpace(){
		let panel = createTemporaryObject(panelComp, testCase)
		useOrganizations(panel, organizations("Owner"))
		panel.openMenu()
		verify(menuRow("SwitchSpace") !== null, "The menu starts with the space the user works in")
		compare(menuActions(), ["OrganizationSettings", "Profile", "Logout"])
		closeDialogs()

		AuthorizationController.currentTenantId = ""
		panel.openMenu()
		compare(menuActions(), ["PersonalSpaceSettings", "Profile", "Logout"])

		// The spaces open next to the menu, which keeps its rows
		let menu = ModalDialogManager.topItem
		let menuRows = menu.model.count
		panel.openSpaces(menu, menu)
		tryCompare(ModalDialogManager, "count", 2)
		let actions = menuActions()
		verify(actions.indexOf("NoOrganization") >= 0)
		compare(actions.indexOf("Profile"), -1, "The spaces alone")
		compare(menu.model.count, menuRows)
		verify(!menu.shortcutsEnabled, "The keys are the spaces'")
		closeDialogs()
	}

	function test_railSwitchesSpaces(){
		let panel = createTemporaryObject(panelComp, testCase)
		panel.spacesInMenu = false
		let list = organizations("Owner")
		list[0].role = "Owner"
		useOrganizations(panel, list)
		let switcher = createTemporaryObject(switcherComp, testCase.parent, {"userPanel": panel})
		compare(switcher.spaceName, "Old name")
		compare(switcher.spaceRole, "Owner")
		switcher.openSpaces()
		let menu = ModalDialogManager.topItem
		compare(menu.model.get(0).itemType, "heading")
		compare(menu.model.get(1).id, "NoOrganization")
		compare(menu.model.get(menu.model.count - 1).id, "OrganizationSettings")
		compare(menu.selectableIds().slice(0, 2), ["NoOrganization", "Organization:other-id"])
		tryVerify(function(){ return findChild(menu, "PopupItem_Organization:tenant-id") !== null })
		menu.onKeyboardDown()
		compare(menu.selectedId, "NoOrganization")
		menu.onReturn()
		tryCompare(switcher, "switching", true)
		compare(AuthorizationController.currentTenantId, "tenant-id")
		switcher.openSpaces()
		compare(ModalDialogManager.count, 0)
	}

	function test_longListKeepsSpacesBelowSwitcher(){
		let panel = createTemporaryObject(panelComp, testCase)
		let list = organizations("Owner")
		for (let i = 0; i < 10; i++)
			list.push({"id": "test-" + i, "name": "Team " + i, "role": "Member", "isActive": true})
		useOrganizations(panel, list)
		panel.__organizationsTotalCount = list.length
		let switcher = createTemporaryObject(switcherComp, testCase.parent, {"userPanel": panel, "y": 75})
		switcher.openSpaces()
		let menu = ModalDialogManager.topItem
		tryVerify(function(){ return menu.height > 0 })
		compare(menu.model.get(1).id, "NoOrganization")
		compare(menu.model.get(3).itemType, "filter")
		verify(menu.y >= switcher.y + switcher.height)
		verify(menu.y + menu.height <= ModalDialogManager.activeView.height)
		verify(menu.organizationsHeight < list.length * menu.spaceHeight)
	}

	function blockSwitch(request){
		request.blocked = true
	}

	function test_blockedSwitchKeepsCurrentSpace(){
		let panel = createTemporaryObject(panelComp, testCase)
		AuthorizationController.checkImplicitTenantSwitch.connect(testCase.blockSwitch)
		panel.__chooseSpace("NoOrganization")
		AuthorizationController.checkImplicitTenantSwitch.disconnect(testCase.blockSwitch)
		compare(AuthorizationController.currentTenantId, "tenant-id")
		verify(!AuthorizationController.tenantSwitchInProgress)
		compare(panel.__chosenSpace, null)
	}

	// Listed for its owner only to be activated again: chosen, it asks, then it is activated and worked in
	function test_anInactiveOrganizationIsActivatedFromTheList_data(){
		return [
			{"tag": "yes", "answer": Enums.yes, "commands": ["SetTenantActive", "SelectTenant"]},
			{"tag": "no", "answer": Enums.no, "commands": []}
		]
	}

	function test_anInactiveOrganizationIsActivatedFromTheList(data){
		AuthorizationController.currentTenantId = ""
		let panel = createTemporaryObject(panelComp, testCase)
		wait(300)
		GqlTestTransport.reset()
		GqlTestTransport.queueResponse("GetUserOrganizations", JSON.stringify({"data": {"GetUserOrganizations": {"totalCount": 1, "organizations": [
			{"id": "other-id", "name": "Other", "isActive": false, "isOwner": true, "role": "Owner", "isDelegated": false}]}}}))
		AuthorizationController.notifyOrganizationsChanged()
		tryVerify(function(){ return panel.__organizationsList.length === 1 }, 3000)
		panel.fillOrganizationsModel()
		compare(panel.__findOrganization("other-id").isActive, false)

		GqlTestTransport.reset()
		GqlTestTransport.queueResponse("SetTenantActive", JSON.stringify({"data": {"SetTenantActive": {"success": true}}}))
		GqlTestTransport.queueResponse("SelectTenant", JSON.stringify({"data": {"SelectTenant": {"ok": true, "userSession": {
			"userId": "user-id", "tenantId": "other-id", "tenantName": "Other", "accessToken": "selected-access", "refreshToken": "selected-refresh"}}}}))
		panel.__chooseSpace("Organization:other-id")
		compare(ModalDialogManager.count, 1, "Asked first")
		compare(GqlTestTransport.requestedCommands(), [])

		ModalDialogManager.topItem.finished(data.answer)
		wait(300)
		let commands = GqlTestTransport.requestedCommands().filter(function(command){ return command === "SetTenantActive" || command === "SelectTenant" })
		compare(commands, data.commands)
	}

	Component {
		id: profileComp
		ProfileGeneralPage {}
	}

	function test_profileResetsSignInSpace(){
		AuthorizationController.rememberLoginOrganization("tenant-id")
		let page = createTemporaryObject(profileComp, testCase.parent)
		let reset = findChild(page, "ResetLoginSpace")
		verify(reset && reset.visible)
		reset.clicked()
		compare(AuthorizationController.rememberedLoginOrganization(), "")
		verify(!reset.visible)
		compare(AuthorizationController.currentTenantId, "tenant-id")
	}

	function test_signInKeepsPersonalSpaceAvailable(){
		let list = organizations("Owner")
		ModalDialogManager.openDialog(choiceComp, {"organizations": list})
		let dialog = ModalDialogManager.topItem
		tryVerify(function(){ return dialog.shownRows.length === 3 })
		compare(dialog.chosenTenantId, "")
		dialog.searchText = "Other"
		compare(dialog.chosenTenantId, "other-id")
		dialog.moveSelection(-1)
		compare(dialog.chosenTenantId, "")
		dialog.moveSelection(1)
		compare(dialog.chosenTenantId, "other-id")
		dialog.searchText = "unknown"
		compare(dialog.shownRows.length, 1)
		compare(dialog.chosenTenantId, "")
	}

	// The page takes the client of the application: without it the user enters the personal space and is not asked
	function test_signInAsksForTheOrganization(){
		AuthorizationController.forgetLoginOrganization()
		let page = createTemporaryObject(signInPageComp, testCase.parent)
		verify(page.profileApiClient !== null, "The page has the client")
		let tenants = [{"id": "other-id", "name": "Other organization", "role": "Member", "isActive": true}]
		GqlTestTransport.queueResponse("GetUserOrganizations", JSON.stringify({"data": {"GetUserOrganizations": {"organizations": tenants, "totalCount": 1}}}))

		AuthorizationController.organizationChooser.chooseOrganization("user-id")

		tryCompare(ModalDialogManager, "count", 1, 3000, "The user is asked where to work")
		let dialog = ModalDialogManager.topItem
		tryVerify(function(){ return dialog.shownRows.length === 2 })
		compare(dialog.shownRows[1].id, "other-id")
	}

	// The settings of the personal space open only in it, on the page asked for; a switch to an organization closes them
	function test_thePersonalSpaceSettingsOpenOnlyInIt(){
		let panel = createTemporaryObject(panelComp, testCase)
		panel.openPersonalSpace("Contracts", "")
		compare(ModalDialogManager.count, 0, "Nothing opens from an organization")

		AuthorizationController.currentTenantId = ""
		panel.openPersonalSpace("Contracts", "")
		tryVerify(function(){ return ModalDialogManager.topItem !== null && ModalDialogManager.topItem.objectName === "PersonalSpaceDialog" }, 3000,
				  "The settings of the personal space open")
		let dialog = ModalDialogManager.topItem
		compare(dialog.initialPageId, "Contracts")
		verify(dialog.contractsApiClient !== null && dialog.connectionsApiClient !== null && dialog.proposalsApiClient !== null)

		AuthorizationController.currentTenantId = "other-id"
		AuthorizationController.tenantSelected("other-id")
		tryCompare(ModalDialogManager, "count", 0)
		closeDialogs()
	}

	// The link of a contract to answer opens it where the user works: no switch, no editor of an organization
	function test_aContractToAnswerOpensWhereTheUserWorks(){
		let panel = createTemporaryObject(panelComp, testCase)
		useOrganizations(panel, organizations("Member"))
		GqlTestTransport.reset()
		NavigationController.navigate("Tenants/MyContract/contract-id", {})
		tryVerify(function(){ return ModalDialogManager.topItem !== null && ModalDialogManager.topItem.contractId === "contract-id" }, 3000,
				  "The answer dialog opens in the organization")
		verify(ModalDialogManager.topItem.objectName !== "OrganizationEditorDialog")
		compare(requestCount("SelectTenant"), 0, "The user stays where it works")
		tryVerify(function(){ return requestCount("GetMyContract") === 1 }, 3000, "The contract is read by its ID")
		closeDialogs()

		// In the personal space it opens over the page of the contracts of its settings
		AuthorizationController.currentTenantId = ""
		panel.openOrganizationPath(["MyContract", "contract-id"])
		tryVerify(function(){ return ModalDialogManager.count === 2 && ModalDialogManager.topItem !== null
								  && ModalDialogManager.topItem.contractId === "contract-id" }, 3000,
				  "The settings of the personal space open with the contract over them")
		compare(requestCount("SelectTenant"), 0)
		closeDialogs()
	}

	// The row of the personal space tells that something waits for the answer of the user there
	function test_thePersonalSpaceRowShowsWhatWaits_data(){
		return [
			{"tag": "nothing", "contracts": 0, "invitations": 0, "badge": false},
			{"tag": "a contract", "contracts": 1, "invitations": 0, "badge": true},
			{"tag": "invitations", "contracts": 0, "invitations": 2, "badge": true}
		]
	}

	function test_thePersonalSpaceRowShowsWhatWaits(data){
		let panel = createTemporaryObject(panelComp, testCase)
		useOrganizations(panel, organizations("Member"))
		GqlTestTransport.reset()
		GqlTestTransport.queueResponse("GetMyContracts", JSON.stringify({"data": {"GetMyContracts": {"contracts": [], "totalCount": data.contracts, "unansweredCount": data.contracts}}}))
		GqlTestTransport.queueResponse("GetMyConnectionRequests", JSON.stringify({"data": {"GetMyConnectionRequests": {"requests": [], "totalCount": data.invitations}}}))
		panel.openMenu()
		tryVerify(function(){ return requestCount("GetMyContracts") >= 1 && requestCount("GetMyConnectionRequests") >= 1 }, 3000,
				  "The menu reads the counts of the personal space when it opens")
		tryCompare(panel, "personalPendingCount", data.contracts + data.invitations)
		// From an organization the row of the current space tells it; among the spaces, the row of the personal space
		tryVerify(function(){ return menuRow("SwitchSpace") !== null && menuRow("SwitchSpace").badge === data.badge }, 3000)
		panel.openSpaces(ModalDialogManager.topItem, ModalDialogManager.topItem)
		tryCompare(ModalDialogManager, "count", 2)
		compare(menuRow("NoOrganization").badge, data.badge)
		closeDialogs()
	}

	function test_theSettingsOpenTheEditor(){
		let panel = createTemporaryObject(panelComp, testCase)
		useOrganizations(panel, organizations("Owner"))
		panel.openOrganizationEditor("", "")
		let dialog = openedEditor()
		compare(dialog.tenantId, "tenant-id")
		compare(dialog.tenantName, "Old name")
		compare(dialog.relationScope, "Owner")
		verify(!dialog.openContractsPage)
		compare(dialog.contractToOpenId, "")
		verify(dialog.canRemove() && !dialog.canLeave())

		// The ownership goes to another member while the dialog is open
		useOrganizations(panel, organizations("Member"))
		compare(dialog.relationScope, "Member")
		verify(!dialog.canRemove() && dialog.canLeave())
		closeDialogs()
	}

	// The links of the notifications open the page they name in the editor of the current organization
	function test_theLinksOpenTheirPage_data(){
		return [
			{"tag": "organization", "path": "Tenants", "contracts": false, "contractId": "", "roleId": ""},
			{"tag": "organization by its id", "path": "Tenants/Tenant/tenant-id", "contracts": false, "contractId": "", "roleId": ""},
			{"tag": "contracts", "path": "Tenants/Contracts", "contracts": true, "contractId": "", "roleId": ""},
			{"tag": "contract", "path": "Tenants/Contract/contract-id", "contracts": false, "contractId": "contract-id", "roleId": ""},
			{"tag": "contract of the organization", "path": "Tenants/Contract/tenant-id/contract-id", "contracts": false, "contractId": "contract-id", "roleId": ""},
			{"tag": "role", "path": "Tenants/Role/role-id", "contracts": false, "contractId": "", "roleId": "role-id"}
		]
	}

	function test_theLinksOpenTheirPage(data){
		let panel = createTemporaryObject(panelComp, testCase)
		useOrganizations(panel, organizations("Member"))
		GqlTestTransport.reset()
		NavigationController.navigate(data.path, {})
		let dialog = openedEditor()
		compare(dialog.tenantId, "tenant-id")
		compare(dialog.openContractsPage, data.contracts)
		compare(dialog.contractToOpenId, data.contractId)
		compare(dialog.roleToOpenId, data.roleId)
		compare(requestCount("SelectTenant"), 0, "The organization is the current one")
		closeDialogs()
	}

	// A link of another organization of the user switches to it first, then opens the page
	function test_aLinkOfAnotherOrganizationSwitchesFirst(){
		let panel = createTemporaryObject(panelComp, testCase)
		useOrganizations(panel, organizations("Member"))
		GqlTestTransport.reset()

		panel.openOrganizationPath(["Contract", "other-id", "contract-id"])
		compare(ModalDialogManager.count, 0, "Nothing opens before the switch")
		compare(requestCount("SelectTenant"), 1)
		compare(GqlTestTransport.parseLastRequest().params.input.tenantId, "other-id")

		// Another switch comes first: the page waits for its own organization
		AuthorizationController.currentTenantId = "third-id"
		AuthorizationController.tenantSelected("third-id")
		wait(50)
		compare(ModalDialogManager.count, 0)
		verify(panel.__pathAfterSwitch === null, "One switch, one chance")

		panel.openOrganizationPath(["Contract", "other-id", "contract-id"])
		AuthorizationController.currentTenantId = "other-id"
		AuthorizationController.tenantSelected("other-id")
		let dialog = openedEditor()
		compare(dialog.tenantId, "other-id")
		compare(dialog.contractToOpenId, "contract-id")
		closeDialogs()

		// A refused switch forgets the page
		panel.openOrganizationPath(["Tenant", "tenant-id"])
		AuthorizationController.tenantSelectionFailed("Access denied")
		verify(panel.__pathAfterSwitch === null)
		closeDialogs()
	}

	// The notification of an invitation opens the invitations: the user cannot switch to that organization yet
	function test_aLinkOfAnInvitationOpensTheInvitations(){
		let panel = createTemporaryObject(panelComp, testCase)
		useOrganizations(panel, organizations("Member"))
		AuthorizationController.pendingInvitations = [{"id": "invitation-id", "tenantId": "new-id", "tenantName": "IronBit"}]
		GqlTestTransport.reset()

		panel.openOrganizationPath(["Tenant", "new-id"])
		compare(requestCount("SelectTenant"), 0)
		compare(menuRow("invitation-id").name, "IronBit")
		let menu = ModalDialogManager.topItem
		compare(menu.selectableIds(), ["BackToSpaces", "Accept:invitation-id", "Reject:invitation-id"])
		menu.onKeyboardDown()
		menu.onKeyboardDown()
		compare(menu.selectedId, "Accept:invitation-id")
		menu.onReturn()
		compare(requestCount("AcceptTenantInvitation"), 1)
		compare(ModalDialogManager.topItem, menu, "The menu stays for the next invitation")
		menu.onKeyboardDown()
		menu.onReturn()
		compare(requestCount("RejectTenantInvitation"), 1)
		closeDialogs()

		// Answered meanwhile: the organization is one of the user's
		AuthorizationController.pendingInvitations = []
		panel.openOrganizationPath(["Tenant", "new-id"])
		compare(requestCount("SelectTenant"), 1)
		closeDialogs()
	}

	// A new organization needs the permission to add one; the user works in it once it is stored
	function test_aNewOrganization(){
		let panel = createTemporaryObject(panelComp, testCase)
		let previousPermissions = AuthorizationController.userTokenProvider.permissions
		AuthorizationController.userTokenProvider.permissions = []
		verify(!panel.canCreateOrganization())
		panel.createOrganization()
		compare(ModalDialogManager.count, 0)

		AuthorizationController.userTokenProvider.permissions = ["/OrganizationManagement/Add"]
		verify(panel.canCreateOrganization())
		panel.createOrganization()
		let dialog = openedEditor()
		compare(dialog.tenantId, "")
		closeDialogs()
		AuthorizationController.userTokenProvider.permissions = previousPermissions

		GqlTestTransport.reset()
		panel.__organizationCreated("new-id", "New", false)
		compare(requestCount("SelectTenant"), 0, "An inactive one is not switched to")
		panel.__organizationCreated("new-id", "New", true)
		compare(requestCount("SelectTenant"), 1)
		compare(GqlTestTransport.parseLastRequest().params.input.tenantId, "new-id")
		closeDialogs()
	}

	// Inside an organization the session carries the scope of the organization: without the permission there, the
	// superuser too gets no offer the server would refuse
	function test_aSubOrganizationNeedsThePermissionInTheOrganization(){
		let panel = createTemporaryObject(panelComp, testCase)
		let previousPermissions = AuthorizationController.userTokenProvider.permissions
		let previousSuperuser = AuthorizationController.userTokenProvider.isSuperuser
		let previousTenantId = AuthorizationController.currentTenantId
		AuthorizationController.userTokenProvider.isSuperuser = true
		AuthorizationController.userTokenProvider.permissions = ["/OrganizationManagement/View"]

		AuthorizationController.currentTenantId = ""
		verify(panel.canCreateOrganization(), "In the personal space the superuser creates organizations")

		AuthorizationController.currentTenantId = "tenant-id"
		verify(!panel.canCreateOrganization(), "The organization does not give the permission")
		panel.createOrganization()
		compare(ModalDialogManager.count, 0)

		AuthorizationController.userTokenProvider.permissions = ["/OrganizationManagement/Add"]
		verify(panel.canCreateOrganization(), "The organization gives the permission")

		AuthorizationController.currentTenantId = previousTenantId
		AuthorizationController.userTokenProvider.isSuperuser = previousSuperuser
		AuthorizationController.userTokenProvider.permissions = previousPermissions
	}

	// Left or removed, the current organization gives way to the personal space. Its token is refused from now on:
	// the refresh opens the session without it, and nothing is read with that token meanwhile
	function test_aLeftOrganization(){
		let panel = createTemporaryObject(panelComp, testCase)
		wait(300)
		GqlTestTransport.reset()
		panel.__organizationLeft("other-id")
		compare(requestCount("RefreshToken"), 0, "Another organization was left: the user stays")
		tryCompare(testCase, "organizationsRequestCount", 1, 3000)

		GqlTestTransport.reset()
		panel.__organizationLeft("tenant-id")
		AuthorizationController.tenantMembershipRemoved("tenant-id", "user-id")
		wait(300)
		compare(requestCount("RefreshToken"), 1)
		compare(requestCount("SelectTenant"), 0, "The token of the removed organization cannot select")
		compare(requestCount("GetUserOrganizations"), 0, "Read after the session goes on without the organization")
		AuthorizationController.__endSessionWork()
		closeDialogs()
	}
}
