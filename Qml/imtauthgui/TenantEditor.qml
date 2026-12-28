// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtdocgui 1.0
import imtauthgui 1.0
import imtauthTenantsSdl 1.0

/**
 * TenantEditor
 *
 * Thin orchestrator that composes:
 *   - TenantEditorStateManager  — local UI state + pure logic
 *   - an injected `apiClient` (abstract TenantManagementApiClient) — transport
 *   - the page components (General / Members / Roles / Groups / Permissions)
 *
 * The editor itself does NOT depend on any concrete transport (no GQL/SDL transport
 * imports). The concrete client (e.g. GqlBasedTenantManagementApiClient from
 * imtauthgui) is supplied by the embedding view (e.g. OrganizationEditorDialog).
 *
 * SDL imports here are limited to imtauthTenantsSdl (TenantData type of the model).
 */
DocumentViewBase {
	id: container

	anchors.fill: parent
	contentColor: Style.baseColor

	// GitHub-like typography applied locally within TenantEditor scope
	// font.family: "Segoe UI, Helvetica, Arial, sans-serif"

	property TenantData tenantData: model

	/**
	 * Injected transport implementing the TenantManagementApiClient contract.
	 * Must be set by the embedding view before the editor becomes active.
	 */
	property var apiClient: null

	// Injected transport implementing the ContractsApiClient contract: the contracts, their catalogs and the directory
	property var contractsApiClient: null

	// Injected transport implementing the UserConnectionsApiClient contract: the users connected to the organization
	property var connectionsApiClient: null

	// Injected transport implementing the ContractProposalsApiClient contract: the contracts the users propose
	property var proposalsApiClient: null

	// Injected factory of the representation controller of the General page of a stored organization (TenantPropertiesRepresentationController)
	property Component propertiesControllerComp: null
	property string contractToOpenId: ""
	signal contractOpenHandled()

	onContractToOpenIdChanged: container.showRequestedContract()

	property bool openContractsPage: false
	signal contractsPageOpenHandled()

	onOpenContractsPageChanged: container.showRequestedContractsPage()

	function showRequestedContractsPage() {
		if (container.openContractsPage && multiPageView && multiPageView.getIndexById("Contracts") >= 0) {
			container.__openPage("Contracts")
			container.contractsPageOpenHandled()
		}
	}

	function showRequestedContract() {
		if (container.contractToOpenId === "" || !multiPageView)
			return
		if (multiPageView.getIndexById("Contracts") >= 0)
			container.__openPage("Contracts")
	}

	// A proposal of a user asked for by a notification, opened on the page of the proposals
	property string proposalToOpenId: ""
	signal proposalOpenHandled()

	onProposalToOpenIdChanged: container.showRequestedProposal()

	// A proposal the overview opens: its own id, so the link given by the host stays bound
	property string __overviewProposalId: ""

	function openProposal(proposalId) {
		container.__overviewProposalId = proposalId
		container.__openPage("ContractProposals")
	}

	function showRequestedProposal() {
		if (container.proposalToOpenId === "" || !multiPageView || multiPageView.getIndexById("ContractProposals") < 0)
			return
		container.__openPage("ContractProposals")
	}

	// The commands of the whole organization belong to its page General
	// The dangerous actions shown under the profile; the dialog of the organization decides and does them
	property bool canLeave: false
	property bool canRemove: false
	property bool dangerActionsBusy: false
	signal leaveRequested()
	signal removeRequested()

	readonly property bool isGeneralPageShown: multiPageView.currentIndex >= 0 && multiPageView.currentIndex === multiPageView.getIndexById("General")

	// A page asked for by a notification, such as the connected users
	property string pageToOpenId: ""
	signal pageOpenHandled()

	onPageToOpenIdChanged: container.showRequestedPage()

	function showRequestedPage() {
		if (container.pageToOpenId === "" || !multiPageView || multiPageView.getIndexById(container.pageToOpenId) < 0)
			return
		container.__openPage(container.pageToOpenId)
		container.pageOpenHandled()
	}

	// A role asked for by a link (a parent role, a role of a member or a group), opened on the page Roles
	property string roleToOpenId: ""
	signal roleOpenHandled()

	onRoleToOpenIdChanged: container.showRequestedRole()

	function showRequestedRole() {
		var roleId = container.roleToOpenId
		if (roleId === "" || !multiPageView || multiPageView.getIndexById("Roles") < 0)
			return
		container.roleOpenHandled()
		container.__closeCurrentEditor(function(closed) {
			if (!closed)
				return
			container.__openPage("Roles")
			var rolesPage = multiPageView.getPageById("Roles")
			if (!rolesPage)
				return
			rolesPage.requestCloseEditor(function(isClosed) {
				if (!isClosed)
					return
				// By the row of the list, for the name in the header; a list not loaded yet opens it by id.
				rolesPage.openItem(roleId)
				if (!rolesPage.editorOpen)
					rolesPage.openEdit(roleId, "", "")
			})
		})
	}

	/**
	 * Exposed so that the embedding view can bind commandsPanelVisible: isNewTenant.
	 * After save, m_id is populated → isNewTenant becomes false → panel hides.
	 */
	readonly property bool isNewTenant: stateManager_.isNewTenant

	// The view hosting the editor when it continues its header (SingleDocumentCollectionView): the section shown and
	// the editor open in it are added after the organization, and the pages show no header of their own
	property var __headerHost: null
	// A close of an editor of a page is in progress: the header does not start another one
	property bool __navigating: false

	onDocumentManagerViewChanged: {
		if (container.documentManagerView && typeof container.documentManagerView.addDocumentSubHeader === "function"){
			container.__headerHost = container.documentManagerView
			container.__headerHost.subHeaderNavigator = container
			container.updateSubHeaders()
		}
	}

	Component.onCompleted: Events.subscribeEvent("NotificationsReceived", container.__onNotificationsReceived)

	Component.onDestruction: {
		Events.unSubscribeEvent("NotificationsReceived", container.__onNotificationsReceived)
		if (container.__headerHost && container.__headerHost.subHeaderNavigator === container)
			container.__headerHost.subHeaderNavigator = null
	}

	// A request or a proposal of a user counts the badges again
	function __onNotificationsReceived(items) {
		for (var i = 0; i < items.length; i++) {
			if (items[i].subjectTypeId === "UserConnectionRequest" || items[i].subjectTypeId === "ContractProposal") {
				Qt.callLater(container.updateRequestBadges)
				return
			}
		}
	}

	// The headers past the organization: the section shown, then the editor open in it
	function updateSubHeaders(){
		if (!container.__headerHost)
			return
		container.__headerHost.removeDocumentSubHeader("section")
		var index = multiPageView.currentIndex
		if (index < 0 || index >= multiPageView.pagesModel.count)
			return
		container.__headerHost.addDocumentSubHeader("section", multiPageView.pagesModel.get(index).name)
		var page = multiPageView.getPageByIndex(index)
		if (page && page.editorOpen === true)
			container.__headerHost.addDocumentSubHeader("editor", page.editorTitle)
	}

	function __currentPage(){
		return multiPageView.getPageByIndex(multiPageView.currentIndex)
	}

	function __hasOpenEditor(){
		for (var i = 0; i < multiPageView.pagesModel.count; i++){
			var page = multiPageView.getPageByIndex(i)
			if (page && page.editorOpen === true)
				return true
		}
		return false
	}

	// An editor open in a section (a member, a role, a group) has unsaved changes
	function hasUnsavedEditors(){
		for (var i = 0; i < multiPageView.pagesModel.count; i++){
			var page = multiPageView.getPageByIndex(i)
			if (page && page.editorOpen === true && MainDocumentService.hasUnsavedDocuments(page.documentManager))
				return true
		}
		return false
	}

	// Closes the editor open in the section shown, asking about its unsaved changes
	function __closeCurrentEditor(callback){
		var page = container.__currentPage()
		if (!page || page.editorOpen !== true){
			callback(true)
			return
		}
		container.__navigating = true
		page.requestCloseEditor(function(closed){
			container.__navigating = false
			callback(closed)
		})
	}

	// Closes the editors open in the sections from `index` on, each shown while it is asked about
	function __closeEditorsFrom(index, callback){
		for (var i = index; i < multiPageView.pagesModel.count; i++){
			var page = multiPageView.getPageByIndex(i)
			if (page && page.editorOpen === true){
				var next = i + 1
				multiPageView.activatePage(i)
				container.__closeCurrentEditor(function(closed){
					if (closed)
						container.__closeEditorsFrom(next, callback)
					else
						callback(false)
				})
				return
			}
		}
		callback(true)
	}

	// The navigator of the host header (see SingleDocumentCollectionView.subHeaderNavigator)
	function canNavigateBack(){
		var page = container.__currentPage()
		return !!page && page.editorOpen === true
	}

	function navigateBack(){
		if (container.__navigating)
			return
		container.__closeCurrentEditor(function(closed){})
	}

	// The section header closes the editor open in it, the organization header also goes to the first section
	function navigateToHeader(headerId){
		if (container.__navigating)
			return
		container.__closeCurrentEditor(function(closed){
			if (closed && headerId !== "section")
				multiPageView.activatePage(0)
		})
	}

	// The editors of all sections are closed before the organization: the shown one first, then the hidden ones
	function requestLeave(callback){
		if (container.__navigating){
			callback(false)
			return
		}
		container.__confirmChangesLost(function(confirmed){
			if (!confirmed){
				callback(false)
				return
			}
			container.__closeCurrentEditor(function(closed){
				if (closed)
					container.__closeEditorsFrom(0, callback)
				else
					callback(false)
			})
		})
	}

	// The General and Permissions pages are saved by their own buttons: leaving them unsaved is asked about
	function __confirmChangesLost(callback){
		var generalPage = multiPageView.getPageById("General")
		var permissionsPage = multiPageView.getPageById("Permissions")
		var generalChanged = generalPage && generalPage.hasUnsavedChanges === true
		var permissionsChanged = permissionsPage && permissionsPage.hasUnsavedChanges === true
		if (!generalChanged && !permissionsChanged){
			callback(true)
			return
		}
		ModalDialogManager.showConfirmationDialog(
			qsTr("Discard the changes?"),
			qsTr("The changes of the organization are not saved."),
			function(result){
				callback(result === Enums.yes)
			}, true)
	}

	// The General page of a stored organization is a view of the document with its own representation
	function __connectGeneralPage(page){
		if (stateManager_.isNewTenant || !container.propertiesControllerComp)
			return
		if (!container.documentManager || container.documentId === "" || typeof container.documentManager.onEmbeddedViewCreated !== "function")
			return
		container.documentManager.onEmbeddedViewCreated(container.documentId, page, "Properties", container.propertiesControllerComp)
	}

	// --- Composition root ---
	TenantEditorStateManager {
		id: stateManager_
		tenantData: container.tenantData
		apiClient: container.apiClient
	}

	function updateGui() {
		// The role, group and user editors of the organization offer only its permission scope
		if (container.apiClient && container.tenantData && container.tenantData.m_id !== "")
			container.apiClient.rolePermissionsTenantId = container.tenantData.m_id
		// The General page of a stored organization reads its own representation
		var generalPage = multiPageView.getPageById("General")
		if (generalPage && stateManager_.isNewTenant)
			generalPage.doUpdateGui()
		var permissionsPage = multiPageView.getPageById("Permissions")
		if (permissionsPage)
			permissionsPage.doUpdateGui()
	}

	// Runs inside this editor's change transaction on the shared model, so the pages must not open their own.
	function updateModel() {
		// A stored organization changes the properties of the General page by its own command
		var generalPage = multiPageView.getPageById("General")
		if (generalPage && stateManager_.isNewTenant)
			generalPage.updateModel()
		// The permissions page writes its selection itself when it changes; rewriting it here made every commit,
		// the one of Save included, a change of the model. The members change by their own commands: the saved
		// organization carries none, so its members stay as they are
	}

	// --- Multi-page navigation ---
	// The create/edit editor of a section is shown over the sections, as the next level of a stack (see SimpleCollectionPage.editorHost)
	property var __sectionEditor: null

	function openSectionEditor(editorComponent){
		container.closeSectionEditor(container.__sectionEditor)
		var editor = editorComponent.createObject(sectionEditorArea)
		editor.anchors.fill = sectionEditorArea
		container.__sectionEditor = editor
		return editor
	}

	function closeSectionEditor(editor){
		if (!editor)
			return
		if (container.__sectionEditor === editor)
			container.__sectionEditor = null
		editor.destroy()
	}

	Item {
		id: sectionEditorArea
		anchors.fill: parent
		visible: container.__sectionEditor !== null
	}

	MultiPageView {
		id: multiPageView
		anchors.fill: parent
		panelWidth: Style.sizeHintXXS
		visible: container.__sectionEditor === null

		onCurrentIndexChanged: {
			container.updateSubHeaders()
		}

		onPageLoaded: {
			if (pageId === "General")
				container.__connectGeneralPage(pageItem)
		}

		// Three groups: the organization itself, its people, its links to other organizations
		function updatePages() {
			// The page the user is on stays when it is still in the list
			var shownPageId = multiPageView.currentIndex >= 0 ? multiPageView.pagesModel.get(multiPageView.currentIndex).id : ""
			multiPageView.clear()
			container.__resetRequestCounts()

			// The creator picks the permission scope while creating the organization
			if (stateManager_.isNewTenant) {
				multiPageView.addPage("General", qsTr("General"), generalPageComp, "Icons/Settings")
				multiPageView.addPage("Permissions", qsTr("Available permissions"), permissionsPageComp, "Icons/Key")
				multiPageView.currentIndex = 0
				return
			}

			// Eight sections, in the order of the design: Overview, Profile, People, Access, Partners, Documents,
			// Contracts, Catalogs (a section with one page is that page). The ids of the pages stay those of the earlier menu, for the links and the tests.
			var hasContracts = !!container.contractsApiClient
			var canSeeContracts = stateManager_.canViewContracts && hasContracts

			// What waits for the answer of the organization comes first
			multiPageView.addPage("Overview", qsTr("Overview"), overviewPageComp, "Icons/Overview")

			// Profile: what the organization is, and how the others find it
			var canSeeDiscovery = stateManager_.canViewOrganizationConnectionCode || (stateManager_.canEditDirectoryProfile && hasContracts)
			multiPageView.addPage("OrganizationGroup", qsTr("Profile"), null, "Icons/Settings")
			multiPageView.addSubPage("OrganizationGroup", "General", qsTr("General"), generalPageComp)
			if (canSeeDiscovery)
				multiPageView.addSubPage("OrganizationGroup", "Discovery", qsTr("How others find you"), discoveryPageComp)
			multiPageView.toggleExpanded("OrganizationGroup")

			// People: the members of the organization and the invitations
			if (stateManager_.canViewOrganizationMembers)
				multiPageView.addPage("Members", qsTr("People"), membersPageComp, "Icons/MultipleUser")

			// Access: the roles, the groups and the permissions the organization may give
			if (stateManager_.canViewOrganizationRoles || stateManager_.canViewOrganizationGroups || stateManager_.canViewOrganizationPermissions) {
				multiPageView.addPage("AccessGroup", qsTr("Access"), null, "Icons/Key")
				if (stateManager_.canViewOrganizationRoles)
					multiPageView.addSubPage("AccessGroup", "Roles", qsTr("Roles"), rolesPageComp)
				if (stateManager_.canViewOrganizationGroups)
					multiPageView.addSubPage("AccessGroup", "Groups", qsTr("Groups"), groupsPageComp)
				if (stateManager_.canViewOrganizationPermissions)
					multiPageView.addSubPage("AccessGroup", "Permissions", qsTr("Available permissions"), permissionsPageComp)
				multiPageView.toggleExpanded("AccessGroup")
			}

			// Partners: the counterparties, the address book, the connected users, finding a partner
			var canSeeCounterparties = canSeeContracts
			var canSeeAddressBook = stateManager_.canConnectOrganization || stateManager_.canViewOrganizationConnections
			var canSearch = stateManager_.canConnectOrganization && hasContracts && !!container.contractsApiClient.directoryDataProvider
			var canSeeUsers = stateManager_.canViewOrganizationConnections && !!container.connectionsApiClient
			if (canSeeCounterparties || canSeeAddressBook || canSeeUsers || canSearch) {
				multiPageView.addPage("PartnersGroup", qsTr("Partners"), null, "Icons/Participant")
				if (canSeeCounterparties)
					multiPageView.addSubPage("PartnersGroup", "Counterparties", qsTr("Counterparties"), counterpartiesPageComp)
				if (canSeeAddressBook)
					multiPageView.addSubPage("PartnersGroup", "AddressBook", qsTr("Address book"), addressBookPageComp)
				if (canSeeUsers)
					multiPageView.addSubPage("PartnersGroup", "UserConnections", qsTr("Connected users"), userConnectionsPageComp)
				if (canSearch)
					multiPageView.addSubPage("PartnersGroup", "DirectorySearch", qsTr("Find an organization"), directorySearchPageComp)
				multiPageView.toggleExpanded("PartnersGroup")
				container.updateAddressBookBadge()
			}

			// Documents: the documents shared with the partners
			if (container.__canSeeShares())
				multiPageView.addPage("DocumentShares", qsTr("Documents"), documentSharesPageComp, "Icons/Share")

			// Contracts: the contracts, and the proposals of the users when there are any to see.
			// A member with nothing beside the contracts gets one navigation entry instead of a submenu.
			var canSeeProposals = canSeeContracts && !!container.proposalsApiClient
			if (hasContracts && !canSeeProposals) {
				multiPageView.addPage("Contracts", qsTr("Contracts"), contractsPageComp, "Icons/Assignment")
			}
			else if (hasContracts) {
				multiPageView.addPage("ContractsGroup", qsTr("Contracts"), null, "Icons/Assignment")
				multiPageView.addSubPage("ContractsGroup", "Contracts", qsTr("All contracts"), contractsPageComp)
				multiPageView.addSubPage("ContractsGroup", "ContractProposals", qsTr("Proposals of users"), contractProposalsPageComp)
				multiPageView.toggleExpanded("ContractsGroup")
			}

			// Catalogs: what a new contract is made of, and which groups receive the permissions of the partners
			var canSeeCatalogs = (stateManager_.canViewContracts || stateManager_.canEditPartyRoles || stateManager_.canEditContractTypes) && hasContracts
			var canSeeReceived = canSeeContracts && stateManager_.canDistributeContractPermissions
			if (canSeeCatalogs || canSeeReceived) {
				multiPageView.addPage("CatalogsGroup", qsTr("Catalogs"), null, "Icons/FolderClosed")
				if (canSeeCatalogs) {
					multiPageView.addSubPage("CatalogsGroup", "ContractTypes", qsTr("Types of contracts"), contractTypesPageComp)
					multiPageView.addSubPage("CatalogsGroup", "PartyRoles", qsTr("Roles of the parties"), partyRolesPageComp)
				}
				if (canSeeReceived)
					multiPageView.addSubPage("CatalogsGroup", "ReceivedPermissions", qsTr("Received permissions"), receivedPermissionsPageComp)
				multiPageView.toggleExpanded("CatalogsGroup")
			}

			// Audit: the logs of the organization, last
			if (stateManager_.canViewOrganizationAudit || stateManager_.canViewOrganizationSecurityAudit) {
				multiPageView.addPage("AuditGroup", qsTr("Audit"), null, "Icons/History")
				if (stateManager_.canViewOrganizationAudit)
					multiPageView.addSubPage("AuditGroup", "ApplicationLog", qsTr("Application log"), applicationLogPageComp)
				if (stateManager_.canViewOrganizationSecurityAudit)
					multiPageView.addSubPage("AuditGroup", "SecurityLog", qsTr("Security log"), securityLogPageComp)
				multiPageView.toggleExpanded("AuditGroup")
			}

			container.__updateShownPageIds()
			container.updateRequestBadges()
			multiPageView.currentIndex = Math.max(0, multiPageView.getIndexById(shownPageId))
			container.showRequestedContractsPage()
			container.showRequestedContract()
			container.showRequestedProposal()
			container.showRequestedPage()
			container.showRequestedRole()
		}

		Component.onCompleted: {
			container.__builtPagesKey = container.__pagesKey()
			multiPageView.updatePages()
		}
	}

	// Opens a page and calls its function once the page is made, as a quick action of the overview
	function runPageAction(pageId, functionName) {
		container.__openPage(pageId)
		Qt.callLater(function() {
			var page = multiPageView.getPageById(pageId)
			if (page && typeof page[functionName] === "function")
				page[functionName]()
		})
	}

	function __openPage(pageId) {
		multiPageView.activatePage(multiPageView.getIndexById(pageId))
	}

	// A role of the parties waits for the role of the organization created for it on the page Roles,
	// with the roles of the organization known before
	property string __partyRoleWaitingId: ""
	property var __knownRoleIds: []

	Connections {
		target: container.apiClient ? container.apiClient.roleDocumentManager : null

		function onDocumentSaved(documentId) {
			container.__returnToPartyRole()
		}
	}

	// The saved role goes to the roles to give of the role of the parties that asked for it
	function __returnToPartyRole() {
		var partyRoleId = container.__partyRoleWaitingId
		if (partyRoleId === "")
			return
		container.__partyRoleWaitingId = ""
		var rolesPage = multiPageView.getPageById("Roles")
		if (rolesPage)
			rolesPage.requestCloseEditor(function(isClosed) {})
		container.__openPage("PartyRoles")
		var partyRolesPage = multiPageView.getPageById("PartyRoles")
		if (partyRolesPage)
			partyRolesPage.openRoleWithNewRoles(partyRoleId, container.__knownRoleIds)
	}

	// The requests waiting for an answer of the organization are counted on the address book; the server counts them
	property int __addressBookBadgeRequest: 0

	function updateAddressBookBadge() {
		var tenantId = container.tenantData && container.tenantData.m_id ? String(container.tenantData.m_id) : ""
		if (!container.apiClient || tenantId === "" || multiPageView.getIndexById("AddressBook") < 0)
			return
		var requestNumber = ++container.__addressBookBadgeRequest
		container.apiClient.fetchAddressBookPage(tenantId, {"text": "", "partnerIds": [], "offset": 0, "count": 0}, function(data, errorText) {
			// The answer of an older reading is dropped
			if (requestNumber !== container.__addressBookBadgeRequest)
				return
			container.partnerRequestCount = data ? data.incomingRequestCount : -2
			if (!data)
				return
			multiPageView.setPageBadge("AddressBook", data.incomingRequestCount > 0 ? String(data.incomingRequestCount) : "")
			// Other requests may wait though their number is the same
			var overview = multiPageView.getPageById("Overview")
			if (overview)
				overview.refreshPartnerRequests()
		})
	}

	property int __userRequestsBadgeRequest: 0
	// What waits for the answer of the organization, as counted for the badges: -1 while unknown, -2 when it could not be read
	property int partnerRequestCount: -1
	property int userRequestCount: -1
	property int proposalCount: -1
	// The pages the overview may lead to, of those shown
	property var __shownPageIds: []

	// The menu is built anew: a section the user no longer sees keeps no count, and no answer on its way sets one
	function __resetRequestCounts() {
		container.__addressBookBadgeRequest++
		container.__userRequestsBadgeRequest++
		container.__proposalsBadgeRequest++
		container.partnerRequestCount = -1
		container.userRequestCount = -1
		container.proposalCount = -1
	}

	function __updateShownPageIds() {
		var candidates = ["Members", "AddressBook", "UserConnections", "ContractProposals", "Contracts"]
		var shown = []
		for (var i = 0; i < candidates.length; i++) {
			if (multiPageView.getIndexById(candidates[i]) >= 0)
				shown.push(candidates[i])
		}
		container.__shownPageIds = shown
	}
	property int __proposalsBadgeRequest: 0

	// The requests of the users and their proposals that wait for the answer of the organization, the counts only
	function updateRequestBadges() {
		var tenantId = container.tenantData && container.tenantData.m_id ? String(container.tenantData.m_id) : ""
		if (tenantId === "")
			return
		if (container.connectionsApiClient && multiPageView.getIndexById("UserConnections") >= 0) {
			var requestsNumber = ++container.__userRequestsBadgeRequest
			container.connectionsApiClient.fetchUserConnectionRequests(tenantId, {"toAnswerOnly": true, "offset": 0, "count": 0}, function(data, errorText) {
				if (requestsNumber !== container.__userRequestsBadgeRequest)
					return
				container.userRequestCount = data ? data.totalCount : -2
				if (!data)
					return
				multiPageView.setPageBadge("UserConnections", data.totalCount > 0 ? String(data.totalCount) : "")
				var overview = multiPageView.getPageById("Overview")
				if (overview)
					overview.refreshUserRequests()
			})
		}
		if (container.proposalsApiClient && multiPageView.getIndexById("ContractProposals") >= 0) {
			var proposalsNumber = ++container.__proposalsBadgeRequest
			container.proposalsApiClient.fetchOrganizationProposals(tenantId, {"pendingOnly": true, "offset": 0, "count": 0}, function(data, errorText) {
				if (proposalsNumber !== container.__proposalsBadgeRequest)
					return
				container.proposalCount = data ? data.totalCount : -2
				if (!data)
					return
				multiPageView.setPageBadge("ContractProposals", data.totalCount > 0 ? String(data.totalCount) : "")
				var overview = multiPageView.getPageById("Overview")
				if (overview)
					overview.refreshProposals()
			})
		}
	}

	// Notifications come in bursts: one count serves them all
	Timer {
		id: addressBookBadgeTimer
		interval: 100
		onTriggered: {
			container.updateAddressBookBadge()
		}
	}

	// The shares belong to the organization of the session, so only its own editor shows them
	function __canSeeShares() {
		return ApplicationInfoProvider.documentSharingEnabled
			&& (stateManager_.isAdmin || stateManager_.canViewOrganizationConnections)
			&& !!container.tenantData && String(container.tenantData.m_id) === AuthorizationController.getTenantId()
	}

	// The page list follows what the pages depend on, including the organization of the session for the shares
	function __pagesKey() {
		var sessionTenant = container.tenantData && String(container.tenantData.m_id) === AuthorizationController.getTenantId()
		return stateManager_.pagesConfigKey + (sessionTenant ? "S" : "")
	}

	property string __builtPagesKey: ""

	// A representation fills the model field by field and every field flips some of the flags: the pages are rebuilt
	// once, after the model is filled, and only when the list really changes (a rebuild recreates the shown page).
	Timer {
		id: pagesUpdateTimer
		interval: 0
		onTriggered: {
			var key = container.__pagesKey()
			if (key === container.__builtPagesKey)
				return
			// A rebuild destroys the pages with their editors: it waits until the user closes them
			if (container.__hasOpenEditor()){
				pagesUpdateRetryTimer.restart()
				return
			}
			container.__builtPagesKey = key
			multiPageView.updatePages()
			// The rebuilt pages are new: the representation they missed is shown again
			container.doUpdateGui()
		}
	}

	Timer {
		id: pagesUpdateRetryTimer
		interval: 500
		onTriggered: {
			pagesUpdateTimer.restart()
		}
	}

	// The open editors read their commands again when the rights of the user in the organization change
	property string __accessKey: ""

	Timer {
		id: accessTimer
		interval: 0
		onTriggered: {
			if (stateManager_.accessKey === container.__accessKey)
				return
			var isFirst = container.__accessKey === ""
			container.__accessKey = stateManager_.accessKey
			if (!isFirst)
				AuthorizationController.organizationAccessChanged()
		}
	}

	Connections {
		target: stateManager_
		function onIsNewTenantChanged() {
			pagesUpdateTimer.restart()
		}
		function onPagesConfigKeyChanged() {
			pagesUpdateTimer.restart()
		}
		function onAccessKeyChanged() {
			accessTimer.restart()
		}
	}

	Connections {
		target: container.tenantData
		function onM_idChanged() {
			pagesUpdateTimer.restart()
		}
		// The editors of roles, groups and users offer the permission scope of the organization
		function onM_tenantPermissionsChanged() {
			if (container.apiClient)
				container.apiClient.invalidateTenantPermissions()
		}
	}

	// The reasons to read the organization again come in bursts: an own change and its notification,
	// a notification relayed by the API client and by AuthorizationController. One reading serves them all.
	function __refreshRepresentation() {
		if (!stateManager_.isNewTenant && container.representationController)
			representationRefreshTimer.restart()
	}

	// Several invitations sent at once are told in one message
	Timer {
		id: invitationMessageTimer

		property int invitationCount: 0

		interval: 300
		onTriggered: {
			let text = invitationCount > 1 ? qsTr("%1 invitations created successfully").arg(invitationCount) : qsTr("Invitation created successfully")
			invitationCount = 0
			PopupManager.addSuccessMessage(text, true)
		}
	}

	Timer {
		id: representationRefreshTimer
		interval: 100
		onTriggered: {
			if (!stateManager_.isNewTenant && container.representationController)
				container.representationController.updateRepresentationFromDocument()
		}
	}

	// --- Refresh the document when the server confirms membership changes ---
	Connections {
		target: container.apiClient ? container.apiClient.userDocumentManager : null
		function onDocumentSaved(documentId) {
			container.__refreshRepresentation()
		}
	}

	Connections {
		target: container.apiClient
		function onConnectionRequestApproved(connectionId) { addressBookBadgeTimer.restart() }
		function onConnectionRequestRejected() { addressBookBadgeTimer.restart() }
		function onSubscriptionConnectionCodesChanged(notification) { addressBookBadgeTimer.restart() }
		function onSubscriptionsResumed() { addressBookBadgeTimer.restart() }
		function onInvitationCreated() {
			invitationMessageTimer.invitationCount++
			invitationMessageTimer.restart()
		}
		function onOwnershipTransferred() {
			PopupManager.addSuccessMessage(qsTr("Ownership transferred successfully"), true)
		}
		function onRoleCreated() {
			PopupManager.addSuccessMessage(qsTr("Role created successfully"), true)
		}
		function onGroupCreated() {
			PopupManager.addSuccessMessage(qsTr("Group created successfully"), true)
		}
		function onUserCreated() {
			PopupManager.addSuccessMessage(qsTr("User created successfully"), true)
		}
		function onMemberRemoved(userId) {
			if (!container.tenantData || stateManager_.isNewTenant)
				return
			// If the current user left/was removed, force-close the editor
			var currentUserId = container.tenantData.m_currentUserId || ""
			if (currentUserId && userId === currentUserId) {
				// Out of the current organization the session goes on without it: its token cannot select another one.
				// The user left it on their own, where they did it says so
				if (AuthorizationController.currentTenantId === container.tenantData.m_id)
					AuthorizationController.leaveClosedOrganization(container.tenantData.m_id, "")
				else
					PopupManager.addInfoMessage(qsTr("You have left this organization. Closing editor."), true)
				if (container.documentManager && container.documentId)
					container.documentManager.closeDocument(container.documentId)
			}
		}
		function onSubscriptionMembershipRemoved(tenantId, userId) {
			if (!container.tenantData || stateManager_.isNewTenant)
				return
			if (tenantId === container.tenantData.m_id) {
				// If the removed member is the current user, force-close the document
				var currentUserId = container.tenantData.m_currentUserId || ""
				if (currentUserId && userId === currentUserId) {
					// Left or removed by the user: the dialog that does it ends and says so
					if (tenantId === AuthorizationController.organizationClosedByUser)
						return
					// Out of the current organization AuthorizationController continues the session without it and says so
					if (AuthorizationController.currentTenantId !== container.tenantData.m_id)
						PopupManager.addInfoMessage(qsTr("You have been removed from this organization. Closing editor."), true)
					if (container.documentManager && container.documentId)
						container.documentManager.closeDocument(container.documentId)
					return
				}
			}
		}
	}

	// Members and invitations are read again only when the server reports a change of them, whoever made it
	Connections {
		target: AuthorizationController

		function onTenantMembersChanged(tenantId) {
			if (!container.tenantData || stateManager_.isNewTenant)
				return
			if (tenantId === container.tenantData.m_id) {
				container.__refreshRepresentation()
			}
		}
	}

	// =========================================================================
	// Page factories — each delegates to a dedicated component file.
	// =========================================================================
	Component {
		id: overviewPageComp

		TenantOverviewPage {
			tenantId: container.tenantData && container.tenantData.m_id ? String(container.tenantData.m_id) : ""
			apiClient: container.apiClient
			connectionsApiClient: container.connectionsApiClient
			proposalsApiClient: container.proposalsApiClient
			canAnswerPartners: stateManager_.canManageOrganizationConnections
			canAnswerUsers: stateManager_.canConnectOrganization
			canAddPartner: stateManager_.canConnectOrganization
			canCreateContract: stateManager_.canEditContracts
			shownPageIds: container.__shownPageIds
			partnerRequestCount: container.partnerRequestCount
			userRequestCount: container.userRequestCount
			proposalCount: container.proposalCount
			onOpenPageRequested: container.__openPage(pageId)
			onOpenProposalRequested: container.openProposal(proposalId)
			onPageActionRequested: container.runPageAction(pageId, functionName)
			onAnswered: {
				container.updateAddressBookBadge()
				container.updateRequestBadges()
			}
		}
	}

	Component {
		id: generalPageComp

		// A new organization is the model itself; a stored one gets its representation when the page is connected to the document
		TenantGeneralPage {
			id: tenantGeneralPage

			model: stateManager_.isNewTenant ? container.tenantData : null
			tenantData: container.tenantData
			stateManager: stateManager_
			canLeave: container.canLeave
			canRemove: container.canRemove
			dangerActionsBusy: container.dangerActionsBusy

			onLeaveRequested: container.leaveRequested()
			onRemoveRequested: container.removeRequested()

			onHasUnsavedChangesChanged: {
				multiPageView.setPageUnsaved("General", tenantGeneralPage.hasUnsavedChanges)
			}

			// The form holds the name, so the requirement lives with the page
			PageRequirement {
				pageView: multiPageView
				pageId: "General"
				name: qsTr("Name")
				isMissing: tenantGeneralPage.nameMissing
			}
		}
	}

	Component {
		id: membersPageComp

		TenantMembersPage {
			model: container.tenantData
			stateManager: stateManager_
			apiClient: container.apiClient
			headerHost: container.__headerHost ? container : null
			editorHost: container.__headerHost ? container : null
		}
	}

	Component {
		id: rolesPageComp

		TenantRolesPage {
			id: tenantRolesPage

			model: container.tenantData
			stateManager: stateManager_
			apiClient: container.apiClient
			headerHost: container.__headerHost ? container : null
			editorHost: container.__headerHost ? container : null

			// A role editor closed without saving gives the role of the parties nothing
			onEditorOpenChanged: {
				if (!tenantRolesPage.editorOpen)
					container.__partyRoleWaitingId = ""
			}
		}
	}

	Component {
		id: groupsPageComp

		TenantGroupsPage {
			model: container.tenantData
			stateManager: stateManager_
			apiClient: container.apiClient
			headerHost: container.__headerHost ? container : null
			editorHost: container.__headerHost ? container : null
		}
	}

	Component {
		id: permissionsPageComp

		TenantPermissionsPage {
			id: tenantPermissionsPage
			model: container.tenantData
			stateManager: stateManager_
			apiClient: container.apiClient

			onHasUnsavedChangesChanged: {
				multiPageView.setPageUnsaved("Permissions", tenantPermissionsPage.hasUnsavedChanges)
			}
		}
	}


	// The contracts page shows only the contracts with this counterparty, as the counterparties page asked
	property string contractsCounterpartyId: ""
	property string contractsCounterpartyName: ""

	function showContractsWith(counterpartyId, counterpartyName) {
		container.contractsCounterpartyName = counterpartyName
		container.contractsCounterpartyId = counterpartyId
		container.__openPage("Contracts")
	}

	Component {
		id: counterpartiesPageComp

		TenantCounterpartiesPage {
			model: container.tenantData
			stateManager: stateManager_
			apiClient: container.apiClient
			contractsApiClient: container.contractsApiClient

			onContractsRequested: {
				container.showContractsWith(counterpartyId, counterpartyName)
			}
		}
	}

	Component {
		id: addressBookPageComp

		TenantPartnersPage {
			model: container.tenantData
			stateManager: stateManager_
			apiClient: container.apiClient
			contractsApiClient: container.contractsApiClient
			connectionsApiClient: container.connectionsApiClient
			headerHost: container.__headerHost ? container : null
			editorHost: container.__headerHost ? container : null
			canFindInDirectory: multiPageView.getIndexById("DirectorySearch") >= 0

			onFindInDirectoryRequested: {
				container.__openPage("DirectorySearch")
			}
		}
	}

	Component {
		id: userConnectionsPageComp

		UserConnectionsPage {
			side: "Organization"
			title: qsTr("Connected users")
			apiClient: container.connectionsApiClient
			tenantId: container.tenantData && container.tenantData.m_id ? String(container.tenantData.m_id) : ""
			stateManager: stateManager_

			onCommandSucceeded: container.updateRequestBadges()
		}
	}

	Component {
		id: directorySearchPageComp

		TenantDirectorySearchPage {
			model: container.tenantData
			stateManager: stateManager_
			apiClient: container.apiClient
			contractsApiClient: container.contractsApiClient
			canEditProfile: stateManager_.canEditDirectoryProfile
			headerHost: container.__headerHost ? container : null
			editorHost: container.__headerHost ? container : null

			onProfileRequested: {
				container.__openPage("Discovery")
			}

			onAddressBookRequested: {
				container.__openPage("AddressBook")
			}
		}
	}

	Component {
		id: discoveryPageComp

		TenantConnectionCodePage {
			model: container.tenantData
			stateManager: stateManager_
			apiClient: container.apiClient
			contractsApiClient: container.contractsApiClient
		}
	}

	Component {
		id: documentSharesPageComp

		TenantDocumentSharesPage {
		}
	}

	Component {
		id: contractsPageComp

		TenantContractsPage {
			model: container.tenantData
			stateManager: stateManager_
			apiClient: container.apiClient
			contractsApiClient: container.contractsApiClient
			headerHost: container.__headerHost ? container : null
			editorHost: container.__headerHost ? container : null
			contractToOpenId: container.__acceptedContractId !== "" ? container.__acceptedContractId : container.contractToOpenId
			counterpartyId: container.contractsCounterpartyId
			counterpartyName: container.contractsCounterpartyName
			onContractOpenHandled: {
				if (container.__acceptedContractId !== "")
					container.__acceptedContractId = ""
				else
					container.contractOpenHandled()
			}
			onCounterpartyFilterCleared: container.showContractsWith("", "")
		}
	}

	// The draft an accepted proposal made, opened on the page Contracts
	property string __acceptedContractId: ""

	function openAcceptedContract(contractId) {
		if (contractId === "" || multiPageView.getIndexById("Contracts") < 0)
			return
		container.__acceptedContractId = contractId
		container.__openPage("Contracts")
	}

	Component {
		id: contractProposalsPageComp

		ContractProposalsPage {
			side: "Organization"
			title: qsTr("Proposals of users")
			apiClient: container.proposalsApiClient
			tenantId: container.tenantData && container.tenantData.m_id ? String(container.tenantData.m_id) : ""
			stateManager: stateManager_
			proposalToOpenId: container.proposalToOpenId !== "" ? container.proposalToOpenId : container.__overviewProposalId

			onProposalOpenHandled: {
				container.__overviewProposalId = ""
				container.proposalOpenHandled()
			}
			onContractCreated: {
				container.openAcceptedContract(contractId)
			}

			onProposalsRead: container.updateRequestBadges()
		}
	}

	Component {
		id: receivedPermissionsPageComp

		TenantReceivedPermissionsPage {
			model: container.tenantData
			stateManager: stateManager_
			apiClient: container.apiClient
			contractsApiClient: container.contractsApiClient
		}
	}

	Component {
		id: partyRolesPageComp

		TenantPartyRolesPage {
			model: container.tenantData
			stateManager: stateManager_
			apiClient: container.apiClient
			contractsApiClient: container.contractsApiClient
			headerHost: container.__headerHost ? container : null
			editorHost: container.__headerHost ? container : null

			onOrganizationRoleCreationRequested: {
				container.__openPage("Roles")
				var rolesPage = multiPageView.getPageById("Roles")
				if (!rolesPage)
					return
				rolesPage.openCreate()
				container.__partyRoleWaitingId = partyRoleId
				container.__knownRoleIds = knownRoleIds
			}
		}
	}

	Component {
		id: contractTypesPageComp

		TenantContractTypesPage {
			model: container.tenantData
			stateManager: stateManager_
			contractsApiClient: container.contractsApiClient
			headerHost: container.__headerHost ? container : null
			editorHost: container.__headerHost ? container : null
		}
	}

	Component {
		id: applicationLogPageComp

		TenantAuditLogPage {
			model: container.tenantData
			stateManager: stateManager_
			apiClient: container.apiClient
			logType: "Application"
			titleText: qsTr("Application log")
			descriptionText: qsTr("Changes of the organization, its members, invitations and connections.")
		}
	}

	Component {
		id: securityLogPageComp

		TenantAuditLogPage {
			model: container.tenantData
			stateManager: stateManager_
			apiClient: container.apiClient
			logType: "Security"
			titleText: qsTr("Security log")
			descriptionText: qsTr("Security events of the members of the organization, such as changed rights and ended sessions.")
		}
	}
}
