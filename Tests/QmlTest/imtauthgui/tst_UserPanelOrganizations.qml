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

	function init(){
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
		AuthorizationController.tenantMembershipRemoved("tenant-id", "user-id")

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

		AuthorizationController.__updatePendingInvitations(null)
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
		return [{"id": "tenant-id", "name": "Old name", "role": "", "scope": scope, "isDelegated": scope === "Delegated"},
				{"id": "other-id", "name": "Other", "role": "", "scope": "Owner", "isDelegated": false}]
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

	// "My contracts" opens the profile on the contracts of the user, "Profile" on its first page
	function test_theProfileOpensOnTheContracts(){
		let panel = createTemporaryObject(panelComp, testCase)
		panel.openProfile("Contracts")
		tryVerify(function(){ return ModalDialogManager.topItem !== null && ModalDialogManager.topItem.objectName === "ProfileDialog" }, 3000,
				  "The profile opens")
		compare(ModalDialogManager.topItem.initialPageId, "Contracts")
		closeDialogs()

		panel.openProfile("")
		tryVerify(function(){ return ModalDialogManager.topItem !== null && ModalDialogManager.topItem.objectName === "ProfileDialog" }, 3000)
		compare(ModalDialogManager.topItem.initialPageId, "")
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

	// Left or removed, the current organization gives way to the personal space
	function test_aLeftOrganization(){
		let panel = createTemporaryObject(panelComp, testCase)
		GqlTestTransport.reset()
		panel.__organizationLeft("other-id")
		compare(requestCount("SelectTenant"), 0, "Another organization was left: the user stays")
		panel.__organizationLeft("tenant-id")
		compare(requestCount("SelectTenant"), 1)
		compare(GqlTestTransport.parseLastRequest().params.input.tenantId, "")
		closeDialogs()
	}
}
