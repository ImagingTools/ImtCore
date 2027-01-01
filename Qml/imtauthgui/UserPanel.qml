import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0
import imtgui 1.0
import imtdocgui 1.0
import imtguigql 1.0
import imtauthProfileSdl 1.0

Item {
	id: userPanel;
	
	property var __chosenSpace: null

	function switchOrganization(tenantId, fromMenu) {
		if (tenantId === AuthorizationController.currentTenantId || !userPanel.__canLeaveSpace())
			return
		if (fromMenu)
			userPanel.__chosenSpace = tenantId
		AuthorizationController.selectTenant(tenantId)
	}

	// The edited documents belong to the current space
	function __canLeaveSpace() {
		if (AuthorizationController.canSwitchTenantImplicitly(MainDocumentService.dirtyDocumentsExists()))
			return true
		PopupManager.addWarningMessage(qsTr("Save or close your edited documents before switching spaces."), true)
		return false
	}

	function __logout() {
		if (!MainDocumentService.dirtyDocumentsExists()) {
			userPanel.__endSession()
			return
		}
		ModalDialogManager.showConfirmationDialog(
			qsTr("Logout"),
			qsTr("There are documents with unsaved changes. Log out and lose these changes?"),
			function(result) {
				if (result === Enums.yes)
					userPanel.__endSession()
			}, true)
	}

	function __endSession() {
		// The messages of this user are not for the next one
		PopupManager.closeAllMessages()
		AuthorizationController.logout()
	}

	// Nobody works in an inactive organization: its owner or creator activates it and works in it at once
	function __askToActivate(tenantId, tenantName) {
		if (!userPanel.__canLeaveSpace())
			return
		ModalDialogManager.showConfirmationDialog(
			qsTr("Activate organization"),
			qsTr("\"%1\" is inactive. Activate it and switch to it?").arg(tenantName),
			function(result) {
				if (result !== Enums.yes)
					return
				userPanel.__chosenSpace = tenantId
				AuthorizationController.activateTenant(tenantId)
			}, true)
	}

	property string permissionPath: ""
	// Only the rail row is as wide as the navigation panel; in the classic top
	// panel the row keeps its legacy button-sized geometry.
	width: userPanel.menuPanelRef ? Style.sizeHintXXS : Style.itemSizeL;
	height: userPanel.menuPanelRef ? Style.controlHeightL : Style.controlHeightM;
	
	property bool enabled: false;
	
	property bool isExitButton: false;

	// The panel is a row in the navigation rail: folded it is the account mark
	// alone, open it carries the login and the organisation under it.
	property bool collapsed: false;
	property Item menuPanelRef: null;

	// The spaces are switched from the menu of the account; off where a WorkspaceSwitcher shows them,
	// and the menu keeps the account alone
	property bool spacesInMenu: true;

	// The settings of the application are opened from the menu of the account; off where a button stands for them
	property bool settingsInMenu: false;

	// The item the menu of the account opens at, if it is not this panel
	property Item menuAnchor: null;

	// The WorkspaceSwitcher that shows the spaces, if there is one: a list opened by a link hangs under it too
	property Item spacesSwitcher: null;

	// The space the user works in, as a WorkspaceSwitcher shows it
	readonly property bool personalSpace: userPanel.isPersonalSpace();
	readonly property string currentSpaceName: userPanel.personalSpace ? qsTr("Personal space")
		: (AuthorizationController.currentTenantName || qsTr("Organization"));
	readonly property string currentSpaceRole: userPanel.personalSpace ? qsTr("My documents and contracts")
		: userPanel.__currentOrganization ? userPanel.__roleText(userPanel.__currentOrganization.scope) : "";
	// An invitation to answer, or something waiting in the personal space, wherever the user works
	readonly property bool somethingWaits: AuthorizationController.tenantsEnabled && (AuthorizationController.pendingInvitationsCount > 0
		|| userPanel.personalPendingCount > 0);

	// The rail hangs its settings control on this row while there is width for it.
	property bool settingsButtonVisible: false;
	signal settingsClicked();

	// Concrete transport injected into the Profile dialog; the organization editor dialog makes its own
	property GqlBasedProfileApiClient profileApiClient: GqlBasedProfileApiClient {}

	TenantRelationRules {
		id: relationRules
	}

	// The links of the notifications open the editor of the organization on the page they name:
	// "Tenants/Contracts", "Tenants/Contract/<id>", "Tenants/Role/<id>" in the current organization,
	// "Tenants/Contract/<organization>/<id>" and "Tenants/Tenant/<organization>" in any of the user's, switching to it first.
	// "Tenants/Tenant/<organization>" of an organization that waits for the answer of the user opens the invitations.
	// "Tenants/MyContract/<id>" opens a contract of the user to answer, where the user works;
	// "Tenants/MyProposals/<id>" and "Tenants/MyConnections/<id>" open the personal space on its proposals or organizations
	NavigableItem {
		paths: ["Tenants"]
		forwardRest: false

		onActivated: {
			userPanel.openOrganizationPath(restPath)
		}
	}

	// The page to open once the switch to its organization is done: {tenantId, section, objectId}
	property var __pathAfterSwitch: null
	// The organization created by the user: the switch to it is told when it is done
	property string __createdTenantName: ""

	Component.onCompleted: {
		Events.subscribeEvent("SetUserPanelEnabled", userPanel.setUserPanelEnabled);
		Events.subscribeEvent("NotificationsReceived", userPanel.__onNotificationsReceived);
		userPanel.__loadOrganizations();
	}
	
	Component.onDestruction: {
		Events.unSubscribeEvent("SetUserPanelEnabled", userPanel.setUserPanelEnabled);
		Events.unSubscribeEvent("NotificationsReceived", userPanel.__onNotificationsReceived);
	}

	// A contract or an organization asking the user counts what waits for its answer again, once with the change
	// of the contract the personal space reports for the same notification. A contract of the user also gives it the
	// organization of the contract as a space, or takes it: the spaces are read again
	function __onNotificationsReceived(items){
		for (var i = 0; i < items.length; i++){
			if (items[i].subjectTypeId === "UserContract" || items[i].subjectTypeId === "MyConnection"){
				personalCountsTimer.restart();
				if (items[i].subjectTypeId === "UserContract")
					userPanel.__loadOrganizations();
				return;
			}
		}
	}

	Connections {
		target: AuthorizationController;
		
		function onLoggedIn(){
			userPanel.enabled = true;
			userPanel.__loadOrganizations();
			userPanel.readPersonalCounts();
		}
		
		function onLoggedOut(){
			userPanel.enabled = false;
			userPanel.__chosenSpace = null;
		}

		function onTenantSelected(tenantId){
			userPanel.__loadOrganizations();
			userPanel.readPersonalCounts();

			if (userPanel.__createdTenantName !== "" && tenantId !== "")
				PopupManager.addInfoMessage(qsTr("You are now working in the organization \"%1\".").arg(userPanel.__createdTenantName), true);
			else if (userPanel.__chosenSpace === tenantId)
				PopupManager.addInfoMessage(qsTr("Switched to %1").arg(userPanel.currentSpaceName), true);
			userPanel.__chosenSpace = null;
			userPanel.__createdTenantName = "";

			var pending = userPanel.__pathAfterSwitch;
			userPanel.__pathAfterSwitch = null;
			if (pending && pending.tenantId === tenantId)
				userPanel.__openOrganizationSection(pending.section, pending.objectId);
		}

		function onCheckImplicitTenantSwitch(request){
			if (MainDocumentService.dirtyDocumentsExists())
				request.blocked = true;
		}

		function onTenantSelectionFailed(message){
			userPanel.__chosenSpace = null;
			userPanel.__pathAfterSwitch = null;
			userPanel.__createdTenantName = "";
		}

		function onTenantInvitationAccepted(tenantId, membershipId){
			userPanel.__loadOrganizations();
		}

		function onTenantInvitationRejected(tenantId, membershipId){
			userPanel.__loadOrganizations();
		}

		function onTenantsEnabledChanged(){
			userPanel.__loadOrganizations();
		}

		function onOrganizationsChanged(){
			userPanel.__loadOrganizations();
		}

		function onTenantMembershipRemoved(tenantId, userId){
			// Out of the current organization the session goes on without it, and its selection reads them
			if (tenantId === AuthorizationController.currentTenantId && userId === AuthorizationController.getLoggedUserId())
				return;
			userPanel.__loadOrganizations();
		}

		function onTenantOwnershipTransferred(tenantId){
			userPanel.__loadOrganizations();
		}

		// An open menu shows an accepted or a new invitation at once
		function onPendingInvitationsChanged(){
			contextMenuModel.fillModel();
		}
	}

	Connections {
		target: userPanel.profileApiClient;

		function onOrganizationOperationFailed(message){
			PopupManager.addErrorMessage(message, true);
		}
	}

	// The reasons to read the organizations come in bursts (a login selects an organization too): one request serves them all
	Timer {
		id: organizationsReloadTimer
		interval: 100
		onTriggered: {
			// The session can end while the read waits
			if (!AuthorizationController.tenantsEnabled || !AuthorizationController.userTokenProvider.userId)
				return
			userPanel.__organizationsSearchOnly = false
			// The invitations are not read here: the authorization controller reads them at the login and on their notifications
			userPanel.__sendOrganizationsRequest()
		}
	}
	
	function setUserPanelEnabled(enabled){
		userPanel.enabled = enabled;
	}
	
	function setVisible(visible){
		userPanel.visible = visible;
	}

	function openMenu(){
		if (userPanel.isExitButton){
			userPanel.__logout();
			return;
		}

		// The menu opens on the first organizations, not on the last search
		userPanel.__readOrganizationsAgain();
		contextMenuModel.fillModel();
		// A missed notification must not hide an invitation: the open menu takes the answer at once
		AuthorizationController.refreshPendingInvitations();
		userPanel.readPersonalCounts();

		ModalDialogManager.openDialog(popupMenu, {"model": contextMenuModel});
	}

	// The first organizations are read again whenever the spaces are shown: not every change of the spaces is told to the user.
	// Permissions taken back from the users of a contract reach no notification of theirs, and a contract may have many users
	function __readOrganizationsAgain(){
		userPanel.organizationFilter = "";
		userPanel.__organizationsSearchOnly = false;
		if (AuthorizationController.tenantsEnabled && AuthorizationController.userTokenProvider.userId)
			userPanel.__sendOrganizationsRequest();
	}

	// The list of the spaces: under the item that opened it, or next to the menu of the account
	property bool spacesOpen: false
	property var __spacesAnchor: null
	// The open menu of the account: the spaces stand next to it and close it when one is chosen
	property var __menu: null

	function openSpaces(anchor, menu){
		userPanel.__openSpacesList(anchor, menu, false);
	}

	// The invitations to answer, where the spaces are shown
	function openInvitations(){
		userPanel.__openSpacesList(userPanel.spacesSwitcher, null, true);
	}

	function __openSpacesList(anchor, menu, showInvitations){
		if (userPanel.spacesOpen || AuthorizationController.tenantSwitchInProgress || !AuthorizationController.tenantsEnabled)
			return;
		spacesMenuModel.showInvitations = showInvitations;
		userPanel.__spacesAnchor = anchor;
		userPanel.__menu = menu;
		// The list opens on the first organizations, not on the last search
		userPanel.__readOrganizationsAgain();
		spacesMenuModel.fillModel();
		AuthorizationController.refreshPendingInvitations();
		userPanel.readPersonalCounts();
		userPanel.spacesOpen = true;
		ModalDialogManager.openDialog(popupMenu, {"model": spacesMenuModel, "isSpaces": true});
	}

	// After the list of the spaces closed: the menu closes too, then the command may open its own dialog
	function __chooseSpace(commandId){
		if (userPanel.__menu)
			userPanel.__menu.close();

		if (commandId === "OrganizationSettings"){
			userPanel.openOrganizationEditor("", "");
		}
		else if (commandId === "PersonalSpaceSettings"){
			userPanel.openPersonalSpace("", "");
		}
		else if (commandId === "NoOrganization"){
			if (AuthorizationController.currentTenantId !== "")
				userPanel.switchOrganization("", true);
		}
		else if (commandId === "CreateOrganization"){
			userPanel.createOrganization();
		}
		else if (commandId.indexOf("Organization:") === 0){
			var tenantId = commandId.substring("Organization:".length);
			var organization = userPanel.__findOrganization(tenantId);
			if (organization && !organization.isActive)
				userPanel.__askToActivate(tenantId, organization.name);
			else if (tenantId !== "" && tenantId !== AuthorizationController.currentTenantId)
				userPanel.switchOrganization(tenantId, true);
		}
	}

	// Every row carries the same keys - a ListModel takes its roles from the
	// first item it is given, so a later row cannot introduce one.
	function __appendMenuRow(menuModel, itemType, id, name, icon, isEnabled, checked, badge, detail){
		menuModel.append({
			"itemType": itemType,
			"id": id,
			"tenantId": itemType === "space" ? AuthorizationController.currentTenantId : "",
			"name": name,
			"icon": icon,
			"isEnabled": isEnabled,
			"checked": checked,
			"badge": badge,
			"detail": detail
		});
	}

	function updateHint(){
		if (!userPanel.menuPanelRef){
			return;
		}

		if (userPanel.collapsed && accountArea.containsMouse){
			userPanel.menuPanelRef.showHint(usernameText.text,
				userPanel.mapToItem(userPanel.menuPanelRef, 0, userPanel.height / 2).y);
		}
		else {
			userPanel.menuPanelRef.hideHint();
		}
	}

	// A page the user has no permission for is not in the rail: a command to it would do nothing
	// --- The editor of the current organization ---

	// The relation of the user to the current organization (TenantRelationRules); empty while the list is not read
	// and for the superuser
	function currentRelationScope(){
		var current = userPanel.__currentOrganization;
		if (current && current.id === (AuthorizationController.currentTenantId || ""))
			return current.scope;
		return "";
	}

	// The organization is edited from inside it; a delegated member works in it but does not edit it, the server checks the rest
	function canEditCurrentOrganization(){
		return AuthorizationController.tenantsEnabled && (AuthorizationController.currentTenantId || "") !== ""
			&& userPanel.currentRelationScope() !== "Delegated";
	}

	// Inside an organization the new one is its sub-organization: the server wants the permission in the scope of the
	// organization, which the permissions of the session in it carry. A superuser coming through a product gets no exception
	function canCreateOrganization(){
		if (!AuthorizationController.tenantsEnabled)
			return false;
		if ((AuthorizationController.currentTenantId || "") !== "")
			return PermissionsController.hasPermission(AuthorizationController.getPermissions(), "/OrganizationManagement/Add");
		return PermissionsController.checkPermission("/OrganizationManagement/Add");
	}

	// The user works in no organization: the relations of the user with the organizations are set up here
	function isPersonalSpace(){
		return AuthorizationController.tenantsEnabled && (AuthorizationController.currentTenantId || "") === "";
	}

	// The profile of the user, on the page with the ID; on its first page when empty
	function openProfile(pageId){
		ModalDialogManager.openDialog(profileViewComp, {"initialPageId": pageId});
	}

	// --- The personal space ---

	// The transports of the personal space, made once the user works with organizations
	property var personalContractsApiClient: null
	property var personalConnectionsApiClient: null
	property var personalProposalsApiClient: null

	function __ensurePersonalClients(){
		if (!userPanel.personalContractsApiClient)
			userPanel.personalContractsApiClient = gqlContractsApiClientComp.createObject(userPanel);
		if (!userPanel.personalConnectionsApiClient)
			userPanel.personalConnectionsApiClient = gqlConnectionsApiClientComp.createObject(userPanel);
		if (!userPanel.personalProposalsApiClient)
			userPanel.personalProposalsApiClient = gqlProposalsApiClientComp.createObject(userPanel);
	}

	// The settings of the personal space, on the page with the ID, e.g. "Contracts"; when empty on the contracts
	// waiting for an answer, else on its first page
	function openPersonalSpace(pageId, contractId){
		if (!userPanel.isPersonalSpace())
			return;
		userPanel.__ensurePersonalClients();
		// Opened with no page asked for, it shows the contracts waiting for the answer of the user
		var firstPageId = pageId === "" && userPanel.__personalContractsCount > 0 ? "Contracts" : pageId;
		ModalDialogManager.openDialog(personalSpaceDialogComp, {"initialPageId": firstPageId, "contractToOpenId": contractId});
	}

	// A contract of the user: in the personal space on its page, from an organization in the answer dialog alone
	function openMyContract(contractId){
		if (contractId === "" || !AuthorizationController.tenantsEnabled)
			return;
		if (userPanel.isPersonalSpace()){
			userPanel.openPersonalSpace("Contracts", contractId);
			return;
		}
		userPanel.__ensurePersonalClients();
		ModalDialogManager.openDialog(contractAnswerDialogComp, {"contractId": contractId});
	}

	// What waits for the answer of the user in the personal space: its contracts and the invitations of the organizations
	property int personalPendingCount: 0
	property int __personalContractsCount: 0
	property int __personalInvitationsCount: 0

	function readPersonalCounts(){
		if (!AuthorizationController.tenantsEnabled || !AuthorizationController.userTokenProvider.userId)
			return;
		userPanel.__ensurePersonalClients();
		userPanel.personalContractsApiClient.fetchMyContracts({"count": 0}, function(data, errorText){
			if (data)
				userPanel.__setPersonalCounts(data.unansweredCount, userPanel.__personalInvitationsCount);
		});
		userPanel.personalConnectionsApiClient.fetchMyConnectionRequests({"count": 0, "toAnswerOnly": true}, function(data, errorText){
			if (data)
				userPanel.__setPersonalCounts(userPanel.__personalContractsCount, data.totalCount);
		});
	}

	function __setPersonalCounts(contractsCount, invitationsCount){
		var wasPending = userPanel.personalPendingCount > 0;
		userPanel.__personalContractsCount = contractsCount;
		userPanel.__personalInvitationsCount = invitationsCount;
		userPanel.personalPendingCount = contractsCount + invitationsCount;
		if (wasPending !== (userPanel.personalPendingCount > 0))
			contextMenuModel.fillModel();
	}

	// A change of the contracts comes in bursts: one count serves them all
	Timer {
		id: personalCountsTimer
		interval: 300
		onTriggered: {
			userPanel.readPersonalCounts();
		}
	}

	Connections {
		target: userPanel.personalContractsApiClient

		function onContractNotified(contractId, tenantId){
			personalCountsTimer.restart();
		}

		// Wherever the user answered, the answer changes what waits and the organizations it works in by contract
		function onMyContractAnswered(contractId, isAccepted){
			personalCountsTimer.restart();
			userPanel.__loadOrganizations();
		}
	}

	ContractAnswerSender {
		id: contractAnswerSender
		apiClient: userPanel.personalContractsApiClient
		// A failed answer counts again too; a sent one is counted with myContractAnswered of the client, once
		onAnswerFinished: personalCountsTimer.restart()
	}

	Component {
		id: contractAnswerDialogComp

		ContractAnswerDialog {
			apiClient: userPanel.personalContractsApiClient
			onAnswerChosen: contractAnswerSender.send(contractId, revision, isAccepted, comment)
		}
	}

	Component {
		id: personalSpaceDialogComp

		PersonalSpaceDialog {
			contractsApiClient: userPanel.personalContractsApiClient
			connectionsApiClient: userPanel.personalConnectionsApiClient
			proposalsApiClient: userPanel.personalProposalsApiClient

			onContractsCountRead: userPanel.__setPersonalCounts(count, userPanel.__personalInvitationsCount)
			onInvitationsCountRead: userPanel.__setPersonalCounts(userPanel.__personalContractsCount, count)
		}
	}

	Component {
		id: gqlContractsApiClientComp

		GqlBasedContractsApiClient {}
	}

	Component {
		id: gqlConnectionsApiClientComp

		GqlBasedUserConnectionsApiClient {}
	}

	Component {
		id: gqlProposalsApiClientComp

		GqlBasedContractProposalsApiClient {}
	}

	// section: "", "Contracts", "Contract", "ContractProposal", "UserConnections" or "Role"; objectId: the contract, the proposal or the role

	function openOrganizationEditor(section, objectId){
		if (!userPanel.canEditCurrentOrganization())
			return;
		ModalDialogManager.openDialog(organizationEditorDialogComp, {
			"tenantId": AuthorizationController.currentTenantId,
			"tenantName": AuthorizationController.currentTenantName,
			"openContractsPage": section === "Contracts",
			"contractToOpenId": section === "Contract" ? objectId : "",
			"proposalToOpenId": section === "ContractProposal" ? objectId : "",
			"roleToOpenId": section === "Role" ? objectId : "",
			"pageToOpenId": section === "UserConnections" ? "UserConnections" : ""
		});
	}

	function createOrganization(){
		if (!userPanel.canCreateOrganization())
			return;
		ModalDialogManager.openDialog(organizationEditorDialogComp, {"tenantId": ""});
	}

	// restPath: the path after "Tenants" (see the NavigableItem above)
	function openOrganizationPath(restPath){
		var section = restPath.length > 0 ? String(restPath[0]) : "";
		var tenantId = AuthorizationController.currentTenantId || "";
		var objectId = restPath.length > 1 ? String(restPath[restPath.length - 1]) : "";

		if (section === "MyContract"){
			if (restPath.length === 2)
				userPanel.openMyContract(objectId);
			return;
		}

		if (section === "MyProposals" || section === "MyConnections"){
			if (restPath.length === 2)
				userPanel.openPersonalPage(section === "MyProposals" ? "ContractProposals" : "Organizations");
			return;
		}

		var otherTenantId = "";
		if (section === "Tenant" && restPath.length === 2)
			otherTenantId = objectId;
		if (restPath.length === 3)
			otherTenantId = String(restPath[1]);
		if (restPath.length > 3 || (section === "Tenant" && restPath.length !== 2))
			return;

		if (section === "Tenant" && userPanel.__isInvitedTo(otherTenantId)){
			userPanel.openInvitations();
			return;
		}

		if (otherTenantId !== "" && otherTenantId !== tenantId){
			userPanel.__pathAfterSwitch = {"tenantId": otherTenantId, "section": section, "objectId": objectId};
			userPanel.switchOrganization(otherTenantId);
			return;
		}

		userPanel.__openOrganizationSection(section, objectId);
	}

	function __isInvitedTo(tenantId){
		let invitations = AuthorizationController.pendingInvitations;
		for (let i = 0; i < invitations.length; i++){
			if (invitations[i].tenantId === tenantId)
				return true;
		}
		return false;
	}

	// A page of the personal space, switching to it first
	function openPersonalPage(pageId){
		if (!AuthorizationController.tenantsEnabled)
			return;
		if (userPanel.isPersonalSpace()){
			userPanel.openPersonalSpace(pageId, "");
			return;
		}
		userPanel.__pathAfterSwitch = {"tenantId": "", "section": "Personal", "objectId": pageId};
		userPanel.switchOrganization("");
	}

	function __openOrganizationSection(section, objectId){
		if (section === "Personal")
			userPanel.openPersonalSpace(objectId, "");
		else if (section === "Tenant")
			userPanel.openOrganizationEditor("", "");
		else
			userPanel.openOrganizationEditor(section, objectId);
	}

	// A new organization is worked in at once; an inactive one waits for its activation
	function __organizationCreated(tenantId, tenantName, isActive){
		if (!isActive){
			PopupManager.addInfoMessage(qsTr("The organization \"%1\" was created inactive. Activate it to work in it.").arg(tenantName), true);
			return;
		}
		userPanel.__createdTenantName = tenantName;
		userPanel.switchOrganization(tenantId);
	}

	// The user left or removed the current organization: they work in the personal space, whose selection reads the
	// organizations again. Read now, they would be asked with the token of the closed organization.
	function __organizationLeft(tenantId){
		if (tenantId === AuthorizationController.currentTenantId)
			AuthorizationController.leaveClosedOrganization(tenantId, "");
		else
			AuthorizationController.notifyOrganizationsChanged();
	}

	Component {
		id: organizationEditorDialogComp

		OrganizationEditorDialog {
			permissionPath: userPanel.permissionPath
			// The ownership passed on or received while the dialog is open changes its commands
			relationScope: userPanel.currentRelationScope()

			onOrganizationCreated: {
				userPanel.__organizationCreated(tenantId, tenantName, isActive);
			}

			onOrganizationLeft: {
				userPanel.__organizationLeft(tenantId);
			}
		}
	}

	// --- Organizations list for context menu ---
	// A page of the organizations of the user, the current one first; the server finds the others by name
	property var __organizationsList: []
	property int __organizationsTotalCount: 0
	// The current organization as the server last listed it: its relation decides what the menu offers
	property var __currentOrganization: null

	// Only the organizations scroll in the menu; a longer list comes with a filter
	readonly property int organizationsShownCount: 8
	// The most organizations read at once; the others are found by the filter
	property int organizationsPageSize: 50
	readonly property bool __hasOrganizationFilter: userPanel.organizationFilter !== ""
		|| userPanel.__organizationsTotalCount > userPanel.organizationsShownCount
	property string organizationFilter: ""
	property string __requestedOrganizationFilter: ""
	// The answer to a search refills only the organizations, the menu around them stays
	property bool __organizationsSearchOnly: false

	function __sendOrganizationsRequest(){
		userPanel.__requestedOrganizationFilter = userPanel.organizationFilter
		organizationsRequest.send(userPanel.organizationsInput)
	}

	// The filter asks the server: the panel holds only a page of the organizations
	function searchOrganizations(text){
		if (userPanel.organizationFilter === text)
			return
		userPanel.organizationFilter = text
		if (!AuthorizationController.tenantsEnabled || !AuthorizationController.userTokenProvider.userId)
			return
		userPanel.__organizationsSearchOnly = true
		userPanel.__sendOrganizationsRequest()
	}

	function __findOrganization(tenantId){
		for (var i = 0; i < userPanel.__organizationsList.length; i++){
			if (userPanel.__organizationsList[i].id === tenantId)
				return userPanel.__organizationsList[i];
		}
		return null;
	}

	function fillOrganizationsModel(){
		var currentTenantId = AuthorizationController.currentTenantId || "";

		organizationsModel.clear();

		for (var i = 0; i < userPanel.__organizationsList.length; i++) {
			var orgData = userPanel.__organizationsList[i];
			if (!orgData || !orgData.id)
				continue;

			var name = String(orgData.name || "");
			var isCurrent = orgData.id === currentTenantId;

			organizationsModel.append({
				"itemType": "action",
				"id": "Organization:" + orgData.id,
				"tenantId": orgData.id,
				"name": name,
				"icon": "",
				"isEnabled": !isCurrent,
				"checked": isCurrent,
				"badge": false,
				"detail": orgData.isActive ? userPanel.__roleText(orgData.scope) : qsTr("Inactive")
			});
		}
	}

	ListModel {
		id: organizationsModel;
	}

	// The scope of an organization in English: Owner, Creator, Member, Delegated. Asked when it is shown, so it follows the language
	function __roleText(scope){
		if (scope === "Delegated")
			return qsTr("Delegated")
		if (scope === "Owner")
			return qsTr("Owner")
		if (scope === "Creator")
			return qsTr("Creator")
		return qsTr("Member")
	}

	function __loadOrganizations() {
		if (!AuthorizationController.tenantsEnabled || !AuthorizationController.userTokenProvider.userId)
			return
		organizationsReloadTimer.restart()
	}

	GqlSdlRequestSender {
		permissionPath: userPanel.permissionPath
		id: organizationsRequest
		requestType: 0
		gqlCommandId: ImtauthProfileSdlCommandIds.s_getUserOrganizations
		// A search typed A, B, A again: the late answer of the first A is not taken for the last one
		dropOutdatedResponses: true

		sdlObjectComp: Component {
			GetUserOrganizationsPayload {
				onFinished: {
					// A newer search is on its way
					if (userPanel.__requestedOrganizationFilter !== userPanel.organizationFilter)
						return
					var orgs = m_organizations
					var list = []
					var current = null
					if (orgs) {
						for (var i = 0; i < orgs.count; i++) {
							var org = orgs.get(i).item
							if (org) {
								if (String(org.m_id) === AuthorizationController.currentTenantId && org.m_name) {
									AuthorizationController.updateCurrentTenantName(String(org.m_name))
								}
								var isDelegated = org.m_isDelegated || false
								list.push({
									id: org.m_id || "",
									name: org.m_name || org.m_id || "",
									scope: isDelegated ? "Delegated" : String(org.m_role || ""),
									isDelegated: isDelegated,
									isActive: org.m_isActive === true
								})
								if (String(org.m_id) === AuthorizationController.currentTenantId)
									current = list[list.length - 1]
							}
						}
					}
					userPanel.__organizationsList = list
					userPanel.__organizationsTotalCount = m_totalCount > 0 ? m_totalCount : list.length
					// Without a search the current organization is always in the first page: missing, the user is not in it
					if (current !== null || userPanel.__requestedOrganizationFilter === "")
						userPanel.__currentOrganization = current
					if (userPanel.__organizationsSearchOnly)
						userPanel.fillOrganizationsModel()
					else
						contextMenuModel.fillModel()
				}
			}
		}
	}

	property GetUserOrganizationsInput organizationsInput: GetUserOrganizationsInput {
		m_id: AuthorizationController.userTokenProvider.userId
		m_productId: AuthorizationController.productId
		m_text: userPanel.organizationFilter
		m_currentTenantId: AuthorizationController.currentTenantId
		m_count: userPanel.organizationsPageSize
	}

	// Same geometry as a navigation row: the marker spans the rail, the avatar sits
	// on the rail's icon line, and the labels start where every page label does.
	Rectangle {
		id: marker;

		anchors.left: parent.left;
		anchors.leftMargin: Style.marginS;
		anchors.top: parent.top;
		anchors.bottom: parent.bottom;

		width: (userPanel.menuPanelRef ? userPanel.menuPanelRef.width : userPanel.width) - 2 * Style.marginS;

		radius: Style.marginS;
		color: accountArea.containsMouse && userPanel.enabled ? Style.menuPanelItemHoverColor : "transparent";
	}

	Rectangle {
		id: accountAvatar;

		anchors.left: parent.left;
		anchors.leftMargin: userPanel.menuPanelRef ? Style.marginL - (width - Style.menuPanelIconSize) / 2 : (userPanel.width - width) / 2;
		anchors.verticalCenter: userPanel.verticalCenter;

		width: Style.iconSizeL - Style.marginXXS;
		height: width;
		radius: width / 2;

		color: Style.imagingToolsAccentColor;

		Text {
			anchors.centerIn: parent;

			text: Functions.initialsOf(AuthorizationController.userTokenProvider.login);
			color: Style.baseColor;
			font.family: Style.fontFamilyBold;
			font.pixelSize: Style.fontSizeS;
			font.bold: true;
		}
	}

	Column {
		id: accountText;

		anchors.left: accountAvatar.right;
		// Pulled back by the amount the avatar overhangs the rail's icon size, so
		// the login starts on the same line as every page label.
		anchors.leftMargin: Style.marginM - (accountAvatar.width - Style.menuPanelIconSize) / 2;
		anchors.right: invitationCount.visible ? invitationCount.left : settingsButton.visible ? settingsButton.left : marker.right;
		anchors.rightMargin: Style.marginXS;
		anchors.verticalCenter: userPanel.verticalCenter;

		// The classic top panel reserves room for the avatar only, so the login
		// and the organisation are shown in the rail row alone.
		visible: userPanel.menuPanelRef !== null && !userPanel.collapsed;

		Text {
			id: usernameText;

			width: parent.width;

			color: Style.textColor;
			font.family: Style.fontFamily;
			font.pixelSize: Style.fontSizeM;
			text: AuthorizationController.userTokenProvider.login;
			elide: Text.ElideRight;
		}

		Text {
			id: tenantText;

			width: parent.width;

			color: Style.inactiveTextColor;
			font.family: Style.fontFamily;
			font.pixelSize: Style.fontSizeS;
			text: AuthorizationController.currentTenantName ? AuthorizationController.currentTenantName : qsTr("Personal space");
			elide: Text.ElideRight;
			visible: AuthorizationController.tenantsEnabled && userPanel.spacesInMenu && text !== "";
		}

	}

	ClickArea {
		id: accountArea;
		objectName: "UserPanelButton";

		anchors.fill: marker;
		radius: marker.radius;

		enabled: userPanel.enabled;

		onClicked: {
			userPanel.openMenu();
		}

		onContainsMouseChanged: {
			userPanel.updateHint();
		}
	}

	// Declared after the row's own mouse area so the gear takes the clicks that
	// land on it, while the rest of the row still opens the account menu.
	ToolButton {
		id: settingsButton;
		objectName: "PreferenceButton";

		anchors.right: marker.right;
		anchors.rightMargin: Style.marginXS;
		anchors.verticalCenter: userPanel.verticalCenter;

		width: Style.controlHeightM;
		height: width;

		visible: userPanel.settingsButtonVisible && !userPanel.collapsed;

		tooltipText: qsTr("Settings");
		iconSource: "qrc:/" + Style.getIconPath("Icons/Settings", Icon.State.On, Icon.Mode.Normal);

		decorator: Component {
			ToolButtonDecorator {
				icon.width: Style.iconSizeS;
				radius: height / 2;
			}
		}

		onClicked: {
			userPanel.settingsClicked();
		}
	}

	// The pending invitations as the rail shows a badge: the count before the gear, like the one of a page
	Rectangle {
		id: invitationCount
		objectName: "InvitationCount"

		anchors.right: settingsButton.visible ? settingsButton.left : marker.right
		anchors.rightMargin: Style.marginXS
		anchors.verticalCenter: userPanel.verticalCenter

		height: Style.fontSizeXS + Style.marginXS
		width: Math.max(height, invitationCountText.width + Style.marginS)
		radius: height / 2
		visible: accountText.visible && userPanel.spacesInMenu && AuthorizationController.tenantsEnabled && AuthorizationController.pendingInvitationsCount > 0
		color: Style.imagingToolsAccentColor

		Text {
			id: invitationCountText

			anchors.centerIn: parent

			text: AuthorizationController.pendingInvitationsCount
			color: Style.highlightedTextColor
			font.family: Style.fontFamilyBold
			font.pixelSize: Style.fontSizeXS
		}
	}

	// Folded, the row has no room for the count: a dot on the avatar, ringed to stand out of its color
	Rectangle {
		id: invitationDot
		objectName: "InvitationDot"

		anchors.top: accountAvatar.top
		anchors.right: accountAvatar.right
		anchors.topMargin: -Style.marginXXS
		anchors.rightMargin: -Style.marginXXS

		width: Style.spacingM + 2 * border.width
		height: width
		radius: width / 2
		visible: !accountText.visible && userPanel.spacesInMenu && AuthorizationController.tenantsEnabled && AuthorizationController.pendingInvitationsCount > 0
		color: Style.imagingToolsAccentColor
		border.width: Style.marginXXS
		border.color: Style.baseColor
		z: accountAvatar.z + 1
	}

	ListModel {
		id: contextMenuModel;

		Component.onCompleted: {
			fillModel();
		}

		function appendRow(itemType, id, name, icon, isEnabled, checked, badge, detail){
			userPanel.__appendMenuRow(contextMenuModel, itemType, id, name, icon, isEnabled, checked, badge, detail);
		}

		// The space the user works in with the button to switch it, the settings of the space,
		// the profile and the logout. The user is on the panel the menu opens from.
		function fillModel(){
			contextMenuModel.clear();

			if (AuthorizationController.tenantsEnabled && userPanel.spacesInMenu){
				var isPersonal = userPanel.isPersonalSpace();
				var current = userPanel.__currentOrganization;
				// The dot: something waits for the answer of the user in the personal space
				contextMenuModel.appendRow("space", "SwitchSpace",
					isPersonal ? qsTr("Personal space") : (AuthorizationController.currentTenantName || qsTr("Organization")),
					"", true, false, !isPersonal && userPanel.personalPendingCount > 0,
					!isPersonal && current ? userPanel.__roleText(current.scope) : "");
				contextMenuModel.appendRow("separator", "", "", "", false, false, false, "");

				if (userPanel.canEditCurrentOrganization()){
					contextMenuModel.appendRow("action", "OrganizationSettings", qsTr("Organization settings"), "Icons/Settings", true, false, false, "");
					contextMenuModel.appendRow("separator", "", "", "", false, false, false, "");
				}
				else if (isPersonal){
					contextMenuModel.appendRow("action", "PersonalSpaceSettings", qsTr("Personal space settings"), "Icons/Settings", true, false,
						userPanel.personalPendingCount > 0, "");
					contextMenuModel.appendRow("separator", "", "", "", false, false, false, "");
				}
			}

			contextMenuModel.appendRow("action", "Profile", qsTr("Profile"), "Icons/Account", true, false, false, "");
			if (userPanel.settingsInMenu){
				contextMenuModel.appendRow("action", "Preferences", qsTr("Settings"), "Icons/Settings", true, false, false, "");
			}
			contextMenuModel.appendRow("action", "Logout", qsTr("Logout"), "Icons/Exit", true, false, false, "");

			if (userPanel.spacesOpen)
				spacesMenuModel.fillModel();
		}
	}

	ListModel {
		id: spacesMenuModel;

		function appendRow(itemType, id, name, icon, isEnabled, checked, badge, detail){
			userPanel.__appendMenuRow(spacesMenuModel, itemType, id, name, icon, isEnabled, checked, badge, detail);
		}

		property bool showInvitations: false

		function fillModel(){
			var isPersonal = userPanel.isPersonalSpace();
			var invitations = AuthorizationController.pendingInvitations;
			spacesMenuModel.clear();

			if (spacesMenuModel.showInvitations && invitations.length > 0){
				spacesMenuModel.appendRow("action", "BackToSpaces", qsTr("Spaces"), "Icons/Left", true, false, false, "");
				spacesMenuModel.appendRow("heading", "", qsTr("Invitations: %1").arg(invitations.length), "", false, false, false, "");
				for (var j = 0; j < invitations.length; j++){
					spacesMenuModel.appendRow("invitation", invitations[j].id, invitations[j].tenantName || invitations[j].tenantId,
						"", true, false, false, "");
				}
				return;
			}

			spacesMenuModel.showInvitations = false;
			spacesMenuModel.appendRow("heading", "", qsTr("Switch space"), "", false, false, false, "");
			spacesMenuModel.appendRow("action", "NoOrganization", qsTr("Personal space"), "",
				!isPersonal, isPersonal, userPanel.personalPendingCount > 0, qsTr("My documents and contracts"));

			userPanel.fillOrganizationsModel();
			if (userPanel.__organizationsList.length > 0 || userPanel.__hasOrganizationFilter){
				spacesMenuModel.appendRow("caption", "", qsTr("Organizations"), "", false, false, false, "");
				if (userPanel.__hasOrganizationFilter)
					spacesMenuModel.appendRow("filter", "", "", "", false, false, false, "");
				spacesMenuModel.appendRow("organizations", "", "", "", false, false, false, "");
			}

			var hasCreate = userPanel.canCreateOrganization();
			if (invitations.length > 0 || hasCreate || isPersonal || userPanel.canEditCurrentOrganization())
				spacesMenuModel.appendRow("separator", "", "", "", false, false, false, "");
			if (invitations.length > 0)
				spacesMenuModel.appendRow("action", "Invitations", qsTr("Invitations"), "Icons/Message", true, false, false, String(invitations.length));
			if (hasCreate)
				spacesMenuModel.appendRow("action", "CreateOrganization", qsTr("Create organization"), "Icons/Add", true, false, false, "");
			if (userPanel.canEditCurrentOrganization())
				spacesMenuModel.appendRow("action", "OrganizationSettings", qsTr("Organization settings"), "Icons/Settings", true, false, false, "");
			else if (isPersonal)
				spacesMenuModel.appendRow("action", "PersonalSpaceSettings", qsTr("Personal space settings"), "Icons/Settings", true, false, false, "");
		}
	}

	Component {
		id: popupMenu;
		
		PopupMenuDialog {
			id: popupMenuDialog;

			// The list of the spaces, opened next to the menu
			property bool isSpaces: false;

			// While the spaces are open, the keys are theirs
			shortcutsEnabled: popupMenuDialog.isSpaces || !userPanel.spacesOpen;

			Component.onDestruction: {
				if (popupMenuDialog.isSpaces){
					userPanel.spacesOpen = false;
				}
				else if (userPanel.__menu === popupMenuDialog){
					userPanel.__menu = null;
				}
			}

			readonly property int preferredWidth: AuthorizationController.tenantsEnabled ? Style.sizeHintS : Style.sizeHintXS;
			itemWidth: ModalDialogManager.activeView ? Math.min(popupMenuDialog.preferredWidth, ModalDialogManager.activeView.width - 2 * Style.marginS) : popupMenuDialog.preferredWidth;
			readonly property int spaceHeight: Style.controlHeightL + Style.marginL;
			itemHeight: Style.controlHeightS + Style.spacingXS;
			// The menu scrolls only when it does not fit the window even with fewer organizations shown
			shownItemsCount: Math.max(1, Math.floor(popupMenuDialog.availableHeight / popupMenuDialog.itemHeight));
			radius: popupMenuDialog.isSpaces ? Style.radiusL : Style.radiusM;
			opacity: 0;

			// The row under the pointer or keyboard, by its command
			property string selectedId: "";
			readonly property int availableHeight: popupMenuDialog.menuHeightLimit();

			function menuHeightLimit(){
				if (!ModalDialogManager.activeView)
					return 0;

				let limit = ModalDialogManager.activeView.height - 2 * Style.marginM;
				if (popupMenuDialog.isSpaces && !userPanel.__menu && userPanel.__spacesAnchor){
					let anchor = userPanel.__spacesAnchor;
					let below = limit - anchor.mapToItem(null, 0, anchor.height).y - Style.marginS;
					if (below >= Style.sizeHintM)
						return below;
				}

				return limit;
			}

			readonly property int organizationsWantedHeight: (userPanel.__hasOrganizationFilter ? userPanel.organizationsShownCount : organizationsModel.count) * popupMenuDialog.spaceHeight;
			readonly property int organizationsMinHeight: Math.min(popupMenuDialog.organizationsWantedHeight, 2 * popupMenuDialog.spaceHeight);
			// Up to eight organizations, as many as the window leaves room for next to the other rows
			readonly property int organizationsHeight: Math.max(popupMenuDialog.organizationsMinHeight,
				Math.min(popupMenuDialog.organizationsWantedHeight, popupMenuDialog.shownItemsCount * popupMenuDialog.itemHeight - popupMenuDialog.otherRowsHeight(popupMenuDialog.model ? popupMenuDialog.model.count : 0)));

			function isWorkspace(commandId){
				return commandId === "NoOrganization" || String(commandId).indexOf("Organization:") === 0;
			}

			function rowHeight(itemType, commandId){
				if (itemType === "space" || popupMenuDialog.isWorkspace(commandId)){
					return popupMenuDialog.spaceHeight;
				}
				if (itemType === "heading"){
					return Style.controlHeightL;
				}
				if (itemType === "separator"){
					return Style.marginM;
				}
				if (itemType === "caption"){
					return Style.controlHeightS + Style.marginXS;
				}
				if (itemType === "invitation"){
					return Style.controlHeightM + Style.marginXS;
				}
				if (itemType === "filter"){
					return Style.controlHeightM + Style.marginS;
				}
				if (itemType === "organizations"){
					return popupMenuDialog.organizationsHeight;
				}

				return popupMenuDialog.isSpaces ? Style.controlHeightL : popupMenuDialog.itemHeight;
			}

			// The height of the rows besides the organizations; the count makes a binding follow the rows
			function otherRowsHeight(rowsCount){
				var height = 0;
				for (var i = 0; i < rowsCount; i++){
					var itemType = popupMenuDialog.model.get(i).itemType;
					if (itemType !== "organizations"){
						height += popupMenuDialog.rowHeight(itemType, popupMenuDialog.model.get(i).id);
					}
				}

				return height;
			}

			// The row sits at the foot of the rail, so the list has to be placed
			// once its own height is known - otherwise it opens off the bottom.
			onHeightChanged: {
				popupMenuDialog.placeNextToPanel();
			}

			// Only enabled actions can be reached with the keyboard, the shown organizations and the answers to the
			// invitations among them - headers, separators and captions are passed over.
			function selectableIds(){
				var ids = [];
				for (var i = 0; i < popupMenuDialog.model.count; i++){
					var row = popupMenuDialog.model.get(i);
					if ((row.itemType === "action" || row.itemType === "space") && row.isEnabled){
						ids.push(String(row.id));
					}

					if (row.itemType === "invitation"){
						ids.push("Accept:" + row.id, "Reject:" + row.id);
					}

					if (row.itemType === "organizations"){
						for (var j = 0; j < organizationsModel.count; j++){
							if (organizationsModel.get(j).isEnabled){
								ids.push(String(organizationsModel.get(j).id));
							}
						}
					}
				}

				return ids;
			}

			function moveSelection(step){
				var ids = popupMenuDialog.selectableIds();
				if (ids.length === 0){
					return;
				}

				var index = ids.indexOf(popupMenuDialog.selectedId);
				if (index < 0){
					index = step > 0 ? 0 : ids.length - 1;
				}
				else {
					index = Math.max(0, Math.min(ids.length - 1, index + step));
				}

				popupMenuDialog.selectedId = ids[index];
				popupMenuDialog.showSelectedRow();
			}

			// When the menu itself scrolls, the row of the selection is scrolled into view; an organization also in its own list
			function showSelectedRow(){
				if (!popupMenuDialog.decorator_){
					return;
				}

				var isOrganization = false;
				for (var j = 0; j < organizationsModel.count; j++){
					if (String(organizationsModel.get(j).id) === popupMenuDialog.selectedId){
						isOrganization = true;
					}
				}

				for (var i = 0; i < popupMenuDialog.model.count; i++){
					var row = popupMenuDialog.model.get(i);
					var isSelectedRow = isOrganization ? row.itemType === "organizations" : String(row.id) === popupMenuDialog.selectedId;
					if (row.itemType === "invitation"){
						isSelectedRow = popupMenuDialog.selectedId === "Accept:" + row.id || popupMenuDialog.selectedId === "Reject:" + row.id;
					}
					if (isSelectedRow){
						popupMenuDialog.decorator_.repeater.positionViewAtIndex(i, ListView.Contain);
						return;
					}
				}
			}

			function onKeyboardUp(){
				popupMenuDialog.moveSelection(-1);
			}

			function onKeyboardDown(){
				popupMenuDialog.moveSelection(1);
			}

			function onReturn(){
				if (popupMenuDialog.selectableIds().indexOf(popupMenuDialog.selectedId) < 0){
					return;
				}

				popupMenuDialog.choose(popupMenuDialog.selectedId, -1);
			}

			// The space opens the list of the spaces next to the menu, which stays open
			function choose(commandId, index){
				if (commandId === "Invitations" || commandId === "BackToSpaces"){
					popupMenuDialog.selectedId = "";
					spacesMenuModel.showInvitations = commandId === "Invitations";
					spacesMenuModel.fillModel();
					return;
				}

				if (commandId === "SwitchSpace"){
					userPanel.openSpaces(popupMenuDialog, popupMenuDialog);
					return;
				}

				// The menu stays open for the next invitation
				if (commandId.indexOf("Accept:") === 0){
					userPanel.profileApiClient.acceptInvitation(commandId.substring("Accept:".length));
					return;
				}

				if (commandId.indexOf("Reject:") === 0){
					userPanel.profileApiClient.rejectInvitation(commandId.substring("Reject:".length));
					return;
				}

				popupMenuDialog.finished(commandId, index);
			}

			Component {
				id: organizationFilterComp;

				Item {
					width: popupMenuDialog.width;
					height: Style.controlHeightM + Style.marginS;

					SearchTextInput {
						id: organizationFilterInput;

						anchors.left: parent.left;
						anchors.leftMargin: Style.marginM;
						anchors.right: parent.right;
						anchors.rightMargin: Style.marginM;
						anchors.verticalCenter: parent.verticalCenter;

						placeHolderText: qsTr("Find an organization");

						Component.onCompleted: {
							organizationFilterInput.text = userPanel.organizationFilter;
							organizationFilterInput.forceInputFocus();
						}
					}

					Connections {
						target: organizationFilterInput;

						function onTextChanged(){
							if (userPanel.organizationFilter === organizationFilterInput.text){
								return;
							}

							userPanel.searchOrganizations(organizationFilterInput.text);
						}
					}
				}
			}

			Component {
				id: organizationsListComp;

				Item {
					width: popupMenuDialog.width;
					height: popupMenuDialog.organizationsHeight;

					ListView {
						id: organizationsView;

						anchors.fill: parent;

						clip: true;
						boundsBehavior: Flickable.StopAtBounds;

						model: organizationsModel;
						delegate: popupMenuDialog.delegate;
					}

					CustomScrollbar {
						id: organizationsScrollbar;

						z: organizationsView.z + 1;

						anchors.right: organizationsView.right;
						anchors.rightMargin: Style.marginXXS;
						anchors.top: organizationsView.top;
						anchors.bottom: organizationsView.bottom;

						secondSize: Style.marginS;
						targetItem: organizationsView;
					}

					Text {
						anchors.centerIn: parent;

						visible: organizationsModel.count === 0;

						text: qsTr("No organizations found");
						color: Style.inactiveTextColor;
						font.family: Style.fontFamily;
						font.pixelSize: Style.fontSizeS;
					}

					// The organization picked with the keyboard is scrolled into view
					Connections {
						target: popupMenuDialog;

						function onSelectedIdChanged(){
							for (var i = 0; i < organizationsModel.count; i++){
								if (String(organizationsModel.get(i).id) === popupMenuDialog.selectedId){
									organizationsView.positionViewAtIndex(i, ListView.Contain);
									return;
								}
							}
						}
					}
				}
			}

			function placeNextToPanel(){
				if (popupMenuDialog.height === 0){
					return;
				}

				// Opened from a WorkspaceSwitcher, the spaces hang under it, as a drop-down does
				if (popupMenuDialog.isSpaces && !userPanel.__menu && userPanel.__spacesAnchor){
					let anchor = userPanel.__spacesAnchor.mapToItem(null, 0, 0);
					let bottom = ModalDialogManager.activeView.height - popupMenuDialog.height - Style.marginXS;
					popupMenuDialog.x = anchor.x + Style.marginS;
					popupMenuDialog.y = Math.max(Style.marginXS, Math.min(anchor.y + userPanel.__spacesAnchor.height + Style.marginS, bottom));
					popupMenuDialog.opacity = 1;
					return;
				}

				// The spaces stand next to the menu, at the row of the space
				if (popupMenuDialog.isSpaces && userPanel.__menu){
					let menu = userPanel.__menu;
					let viewWidth = ModalDialogManager.activeView.width;
					let viewHeight = ModalDialogManager.activeView.height;
					let right = menu.x + menu.width + Style.marginXS;
					popupMenuDialog.x = right + popupMenuDialog.width <= viewWidth ? right : Math.max(Style.marginXS, menu.x - popupMenuDialog.width - Style.marginXS);
					popupMenuDialog.y = Math.max(Style.marginXS, Math.min(menu.y, viewHeight - popupMenuDialog.height - Style.marginXS));
					popupMenuDialog.opacity = 1;
					return;
				}

				let owner = userPanel.menuAnchor ? userPanel.menuAnchor : userPanel;
				let point = owner.mapToItem(null, Style.marginS, 0);

				popupMenuDialog.x = Math.max(Style.marginXS, Math.min(point.x, ModalDialogManager.activeView.width - popupMenuDialog.width - Style.marginXS));

				if (point.y + owner.height + popupMenuDialog.height > ModalDialogManager.activeView.height){
					// Never above the window: a menu taller than the room above the panel covers the panel
					popupMenuDialog.y = Math.max(Style.marginXS, point.y - popupMenuDialog.height - Style.marginXS);
					popupMenuDialog.isUpwards = true;
				}
				else {
					popupMenuDialog.y = point.y + owner.height + Style.marginXS;
					popupMenuDialog.isUpwards = false;
				}

				popupMenuDialog.opacity = 1;
			}

			delegate: Component {
				Item {
					// The actions are found by their id, as in every popup menu
					objectName: model.itemType === "action" ? "PopupItem_" + model.id : "";

					width: popupMenuDialog.width;

					height: popupMenuDialog.rowHeight(model.itemType, model.id);

					Loader {
						anchors.fill: parent;

						sourceComponent: model.itemType === "organizations" ? organizationsListComp
							: model.itemType === "filter" ? organizationFilterComp
							: null;
					}

					Item {
						id: invitationRow;

						anchors.fill: parent;

						visible: model.itemType === "invitation";

						Text {
							anchors.left: parent.left;
							anchors.leftMargin: Style.marginM + Style.marginXS;
							anchors.right: invitationButtons.left;
							anchors.rightMargin: Style.marginM;
							anchors.verticalCenter: parent.verticalCenter;

							text: model.name;
							textFormat: Text.PlainText;
							color: Style.textColor;
							font.family: Style.fontFamily;
							font.pixelSize: Style.fontSizeM;
							elide: Text.ElideRight;
						}

						Row {
							id: invitationButtons;

							anchors.right: parent.right;
							anchors.rightMargin: Style.marginM;
							anchors.verticalCenter: parent.verticalCenter;

							spacing: Style.spacingS;

							Rectangle {
								width: acceptText.contentWidth + 2 * Style.marginM;
								height: Style.controlHeightS;
								radius: Style.buttonRadius;
								color: Style.buttonPrimaryColor;
								opacity: acceptArea.containsMouse ? 0.85 : 1;

								Text {
									id: acceptText;

									anchors.centerIn: parent;

									text: qsTr("Accept");
									color: Style.buttonPrimaryTextColor;
									font.family: Style.fontFamily;
									font.pixelSize: Style.fontSizeS;
								}

								ClickArea {
									id: acceptArea;

									anchors.fill: parent;

									onClicked: {
										popupMenuDialog.choose("Accept:" + model.id, -1);
									}
								}

								// Around the button: the frame has the color of the button
								FocusRing {
									anchors.margins: -2 * Style.focusRingWidth;
									visible: popupMenuDialog.selectedId === "Accept:" + model.id;
								}
							}

							Rectangle {
								width: rejectText.contentWidth + 2 * Style.marginM;
								height: Style.controlHeightS;
								radius: Style.buttonRadius;
								color: rejectArea.containsMouse ? Style.menuPanelItemHoverColor : "transparent";
								border.width: 1;
								border.color: Style.borderColor;

								Text {
									id: rejectText;

									anchors.centerIn: parent;

									text: qsTr("Reject");
									color: Style.textColor;
									font.family: Style.fontFamily;
									font.pixelSize: Style.fontSizeS;
								}

								ClickArea {
									id: rejectArea;

									anchors.fill: parent;

									onClicked: {
										popupMenuDialog.choose("Reject:" + model.id, -1);
									}
								}

								FocusRing {
									anchors.margins: -2 * Style.focusRingWidth;
									visible: popupMenuDialog.selectedId === "Reject:" + model.id;
								}
							}
						}
					}

					WorkspaceRow {
						id: spaceRow
						objectName: spaceRow.expandable ? "MenuSpaceRow" : ""

						anchors.fill: parent
						expandable: model.itemType === "space"
						visible: spaceRow.expandable || popupMenuDialog.isWorkspace(model.id)
						tenantId: model.tenantId
						name: model.name
						detail: model.detail
						selected: model.checked
						highlighted: model.isEnabled === true && (spaceArea.containsMouse || popupMenuDialog.selectedId === String(model.id))
						pendingCount: model.badge ? userPanel.personalPendingCount : 0

						MouseArea {
							id: spaceArea
							anchors.fill: parent
							enabled: model.isEnabled
							hoverEnabled: true
							cursorShape: Qt.PointingHandCursor

							onClicked: {
								popupMenuDialog.choose(String(model.id), model.index)
							}

							onEntered: {
								popupMenuDialog.selectedId = String(model.id)
							}
						}
					}

					Rectangle {
						anchors.left: parent.left;
						anchors.leftMargin: Style.marginM;
						anchors.right: parent.right;
						anchors.rightMargin: Style.marginM;
						anchors.verticalCenter: parent.verticalCenter;

						height: 1;
						opacity: 0.5;
						color: Style.borderColor;

						visible: model.itemType === "separator";
					}

					Text {
						anchors.left: parent.left;
						anchors.leftMargin: Style.marginM + Style.marginXS;
						anchors.right: parent.right;
						anchors.rightMargin: Style.marginM;
						anchors.verticalCenter: parent.verticalCenter;
						readonly property bool heading: model.itemType === "heading";
						id: caption;
						visible: caption.heading || model.itemType === "caption";

						text: model.name;
						color: caption.heading ? Style.titleColor : Style.subtitleColor;
						font.family: Style.fontFamilyBold;
						font.bold: caption.heading;
						font.pixelSize: caption.heading ? Style.fontSizeL : Style.fontSizeS;
						elide: Text.ElideRight;
					}

					Item {
						id: actionRow;

						anchors.fill: parent;

						visible: model.itemType === "action" && !popupMenuDialog.isWorkspace(model.id);

						// Pointer and keyboard share the same highlight.
						property bool active: model.isEnabled === true && (actionArea.containsMouse || popupMenuDialog.selectedId === String(model.id));

						Rectangle {
							anchors.fill: parent;
							anchors.leftMargin: Style.marginXXS;
							anchors.rightMargin: Style.marginXXS;

							radius: Style.buttonRadius;
							color: actionRow.active ? Style.menuPanelItemHoverColor : "transparent";
						}

						Image {
							id: actionIcon;

							anchors.left: parent.left;
							anchors.leftMargin: Style.marginM + Style.marginXS;
							anchors.verticalCenter: parent.verticalCenter;

							width: Style.menuPanelIconSize;
							height: width;
							sourceSize.width: width;
							sourceSize.height: height;

							visible: model.icon !== "";
							source: model.icon === "" ? "" : "qrc:/" + Style.getIconPath(model.icon, Icon.State.On,
																model.isEnabled || model.checked ? Icon.Mode.Normal : Icon.Mode.Disabled);
							opacity: actionRow.active ? 1.0 : Style.opacityHigh;
						}

						Rectangle {
							anchors.top: actionIcon.top;
							anchors.right: actionIcon.right;

							width: Style.spacingS;
							height: width;
							radius: width / 2;
							color: Style.imagingToolsAccentColor;

							visible: model.badge && actionIcon.visible;
						}

						Text {
							anchors.left: actionIcon.visible ? actionIcon.right : parent.left;
							anchors.leftMargin: actionIcon.visible ? Style.marginM : Style.marginM + Style.marginXS;
							anchors.right: detailText.visible ? detailText.left : parent.right;
							anchors.rightMargin: Style.marginM;
							anchors.verticalCenter: parent.verticalCenter;

							text: model.name;
							textFormat: Text.PlainText;
							color: Style.textColor;
							font.family: Style.fontFamily;
							font.pixelSize: Style.fontSizeM;
							elide: Text.ElideRight;
							verticalAlignment: Text.AlignVCenter;
						}

						Rectangle {
							id: detailText

							anchors.right: parent.right
							anchors.rightMargin: Style.marginL
							anchors.verticalCenter: parent.verticalCenter
							visible: model.id === "Invitations"
							width: invitationLabel.contentWidth + 2 * Style.marginS
							height: Style.iconSizeS + Style.marginXXS
							radius: detailText.height / 2
							color: Style.popupInfoBackgroundColor

							Text {
								id: invitationLabel
								anchors.centerIn: parent
								text: model.detail
								color: Style.imagingToolsAccentColor
								font.family: Style.fontFamilyBold
								font.pixelSize: Style.fontSizeS
							}
						}

						MouseArea {
							id: actionArea;

							anchors.fill: parent;

							enabled: model.isEnabled;
							hoverEnabled: true;
							cursorShape: containsMouse ? Qt.PointingHandCursor : Qt.ArrowCursor;

							onClicked: {
								popupMenuDialog.choose(String(model.id), model.index);
							}

							onEntered: {
								popupMenuDialog.selectedId = String(model.id);
							}
						}
					}
				}
			}

			onFinished: {
				if (popupMenuDialog.isSpaces){
					// Escape or a click outside leaves the menu open
					if (commandId !== ""){
						Qt.callLater(userPanel.__chooseSpace, commandId);
					}
				}
				else if (commandId == "Logout"){
					userPanel.__logout();
				}
				else if (commandId == "Profile"){
					userPanel.openProfile("");
				}
				else if (commandId == "Preferences"){
					userPanel.settingsClicked();
				}
				else if (commandId == "PersonalSpaceSettings"){
					userPanel.openPersonalSpace("", "");
				}
				else if (commandId == "OrganizationSettings"){
					userPanel.openOrganizationEditor("", "");
				}
			}
		}
	}

	Component {
		id: profileViewComp;
		
		Dialog {
			id: dialog;
			objectName: "ProfileDialog";
			// The page of the profile shown first, e.g. "Contracts"
			property string initialPageId: "";
			// A settings-sized window rather than a near full-screen one; it shrinks with a small window.
			width: Math.min(ModalDialogManager.activeView.width - 2 * Style.marginXL, Style.contentWidthMax);
			height: Math.min(ModalDialogManager.activeView.height - 2 * Style.marginXL, Style.sizeHintXXL);
			title: qsTr("Profile");
			canMove: false;
			backgroundColor: Style.baseColor;
			contentComp: Component {
				ProfileView {
					width: dialog.width;
					height: dialog.height - Style.controlHeightL;
					apiClient: userPanel.profileApiClient;
					initialPageId: dialog.initialPageId;
				}
			}
		}
	}
}

