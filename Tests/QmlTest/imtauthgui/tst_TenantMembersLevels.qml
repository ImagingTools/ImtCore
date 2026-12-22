import QtQuick 2.12
import QtTest 1.12
import Acf 1.0
import imtcontrols 1.0
import imtauthgui 1.0

TestCase {
	id: testCase

	name: "TenantMembersLevels"
	when: windowShown

	// Opened dialogs get their items: the tests read and answer them
	Component {
		id: testDialogViewComp

		DialogTestView {
		}
	}

	// A failed test must not leave its confirmation to the next one
	function cleanup(){
		while (ModalDialogManager.count > 0){
			ModalDialogManager.closeDialog()
		}
	}

	readonly property var administratorPermissions: ["/OrganizationManagement/Members/View", "/OrganizationManagement/Members/Edit/Invite"]

	Component {
		id: stateManagerComp

		QtObject {
			property bool canViewOrganizationPermissions: true
			property bool canEditOrganizationMemberPermissions: true
			property bool canInviteOrganizationMember: false
			property bool canExcludeOrganizationMember: false
			property bool canChangeOrganizationMember: false
			property bool isOwner: false

			property bool canCreate: false

			property bool canEdit: false

			function hasAnyPermission(ids){
				if (canCreate && ids.indexOf("/OrganizationManagement/Members/Edit/Add") >= 0)
					return true
				return canEdit && ids.indexOf("/OrganizationManagement/Members/Edit/Change") >= 0
			}
			function hasPermission(id){ return false }
			function isInvitationExpired(expiresAt){ return false }
			function formatInvitationInfo(invitedByName, expiresAt){ return "" }
		}
	}

	// Records what the page sends; the members, the tree and the level Administrator come as from the server
	Component {
		id: apiClientComp

		QtObject {
			property var userDocumentManager: null
			property bool nextUserIsExternal: false
			property string userObjectId: ""
			property var administratorOrganizationPermissions: []
			property var organizationPermissions: []
			property var memberOrganizationPermissions: []
			property string memberOrganizationPermissionsUserId: ""
			property string memberOrganizationPermissionsTenantId: ""
			property var permissionReads: []
			property var sent: []
			// The members as the server keeps them
			property var members: []

			signal organizationPermissionsReceived()
			signal memberPermissionsUpdated()
			signal requestFailed(string message)
			signal memberRemoved(string userId)
			signal invitationCreated()
			signal invitationRevoked(string invitationId)
			signal invitationResent(string invitationId)
			signal ownershipTransferred()

			function fetchOrganizationMemberPage(tenantId, request, callback){
				let rows = []
				for (let i = 0; i < members.length; ++i){
					rows.push({"kind": members[i].kind || "Member", "userId": members[i].id, "userName": members[i].name, "organizationPermissions": members[i].organizationPermissions})
				}
				// As the server: the answer comes after the request
				Qt.callLater(function(){
					callback({"rows": rows.slice(request.offset, request.offset + request.count), "totalCount": rows.length}, "")
				})
			}
			function fetchOrganizationPermissions(tenantId, userId){
				permissionReads.push([tenantId, userId || ""])
			}
			// The answer to a read of the permissions of a member
			function givePermissions(tenantId, userId, permissions){
				organizationPermissions = [{"groupId": "Members", "groupName": "Members", "entries": [
					{"permissionId": "/A", "displayName": "A"}, {"permissionId": "/B", "displayName": "B"}, {"permissionId": "/C", "displayName": "C"}]}]
				memberOrganizationPermissionsTenantId = tenantId
				memberOrganizationPermissionsUserId = userId
				memberOrganizationPermissions = permissions
				organizationPermissionsReceived()
			}
			function setMemberOrganizationPermissionsByUser(tenantId, userId, permissions){
				sent.push({"tenantId": tenantId, "userId": userId, "permissions": permissions})
			}

			// The server applies the last change and says so
			function agree(){
				let change = sent[sent.length - 1]
				let changed = members.slice()
				for (let i = 0; i < changed.length; ++i){
					if (changed[i].id === change.userId){
						changed[i] = {"id": change.userId, "name": changed[i].name, "organizationPermissions": change.permissions}
					}
				}
				members = changed
				memberPermissionsUpdated()
			}
		}
	}

	Component {
		id: selectionComp

		QtObject {
			property var selectedIds: []
			function clear(){ selectedIds = [] }
		}
	}

	Component {
		id: pageComp

		TenantMembersPage {
			width: 800
			height: 600

			// The editor of a new user, counted instead of opened
			property int createCount: 0
			function openCreate(){
				createCount++
			}
		}
	}

	function createPage(stateProperties){
		let apiClient = createTemporaryObject(apiClientComp, testCase, {"members": [
			{"id": "owner", "name": "Owner", "organizationPermissions": []},
			{"id": "admin", "name": "Admin", "organizationPermissions": [administratorPermissions[1], administratorPermissions[0]]},
			{"id": "plain", "name": "Plain", "organizationPermissions": []},
			{"id": "special", "name": "Special", "organizationPermissions": [administratorPermissions[0]]},
			{"id": "external", "name": "External", "organizationPermissions": [], "kind": "External"}
		]})
		let stateManager = createTemporaryObject(stateManagerComp, testCase, stateProperties)
		let page = createTemporaryObject(pageComp, testCase.parent, {
			"apiClient": apiClient,
			"stateManager": stateManager,
			"model": {"m_id": "tenant", "m_ownerId": "owner", "m_creatorId": "", "m_currentUserId": "owner"}
		})
		tryVerify(function(){ return page.__findItemById("special") !== null }, 3000, "The members are shown")

		// The tree arrives with the level Administrator
		apiClient.administratorOrganizationPermissions = administratorPermissions
		apiClient.organizationPermissionsReceived()

		return {"page": page, "apiClient": apiClient, "stateManager": stateManager}
	}

	function roleOf(page, userId){
		let item = page.__findItemById(userId)
		return item ? page.createRow(item).role : null
	}

	// The level is told by the permissions: the set of an administrator in any order, none, or another set
	function test_theLevelOfEveryMember(){
		let context = createPage({})

		compare(roleOf(context.page, "owner"), "Owner")
		compare(roleOf(context.page, "admin"), "Administrator")
		compare(roleOf(context.page, "plain"), "Member")
		compare(roleOf(context.page, "special"), "Special permissions")
	}

	// An external user is listed apart from the members, without their commands
	function test_anExternalUserIsNoMember(){
		let context = createPage({"canExcludeOrganizationMember": true})

		let row = context.page.createRow(context.page.__findItemById("external"))
		compare(row.role, "External user")
		compare(row.status, "Not a member")
		verify(context.page.__isExternalUser("external"))
		verify(!context.page.__isExternalUser("plain"))
		verify(!context.page.hasRowActions("external"), "No command of a member")
		verify(context.page.hasRowActions("plain"))
	}

	// The commands above the members are buttons, which act on the selection; the owner, the current user and
	// an external user are left out of the exclusion
	function test_theHeaderCommandsAreButtons(){
		let context = createPage({"canExcludeOrganizationMember": true, "canCreate": true, "canEdit": true})
		let selection = createTemporaryObject(selectionComp, testCase)
		context.page.selectionManager = selection

		let exclude = findChild(context.page, "MembersExcludeButton")
		let edit = findChild(context.page, "MembersEditButton")
		verify(exclude && edit, "Exclude and Edit are buttons")
		verify(!exclude.enabled, "Nothing selected, nothing to exclude")
		verify(!edit.enabled)

		selection.selectedIds = ["plain"]
		verify(exclude.enabled)
		verify(edit.enabled, "One member is edited")

		selection.selectedIds = ["owner", "plain", "external", "admin"]
		compare(context.page.__excludableSelectedIds(), ["plain", "admin"])
		verify(!edit.enabled, "Several members are not edited at once")

		selection.selectedIds = ["inv_1"]
		verify(!edit.enabled, "An invitation is not edited")
	}

	// The page creates a member or an external user; who may not create gets neither
	function test_createAnExternalUser(){
		let context = createPage({"canCreate": true})

		context.page.createUser(true)
		compare(context.page.createCount, 1)
		verify(context.apiClient.nextUserIsExternal, "The next user is external")

		context.page.createUser(false)
		compare(context.page.createCount, 2)
		verify(!context.apiClient.nextUserIsExternal, "The next user is a member")

		let refused = createPage({})
		refused.page.createUser(true)
		compare(refused.page.createCount, 0)
		verify(!refused.apiClient.nextUserIsExternal)
	}

	// The menu offers the levels the member does not have, and the tree for the fine tuning
	function test_theMenuOffersTheOtherLevels(){
		let context = createPage({})

		compare(context.page.__memberMenuItems("plain"), ["makeAdministrator", "managePermissions"])
		compare(context.page.__memberMenuItems("admin"), ["makeMember", "managePermissions"])
		compare(context.page.__memberMenuItems("special"), ["makeAdministrator", "makeMember", "managePermissions"])
		compare(context.page.__memberMenuItems("owner"), [], "The owner has no level to change")
	}

	// Who may not change the permissions gets no level commands
	function test_noLevelsWithoutTheChangeOfThePermissions(){
		let context = createPage({"canEditOrganizationMemberPermissions": false})

		compare(context.page.__memberMenuItems("plain"), [])
	}

	// A member is made an administrator with the set of the server; the row shows it once the server agrees
	function test_makeAdministratorSendsTheSetOfTheServer(){
		let context = createPage({})

		context.page.applyMemberPermissions("plain", context.apiClient.administratorOrganizationPermissions)
		compare(context.apiClient.sent.length, 1)
		compare(context.apiClient.sent[0].tenantId, "tenant")
		compare(context.apiClient.sent[0].userId, "plain")
		compare(context.apiClient.sent[0].permissions, administratorPermissions)
		compare(roleOf(context.page, "plain"), "Member", "Nothing changes before the answer")

		context.apiClient.agree()
		tryVerify(function(){ return roleOf(context.page, "plain") === "Administrator" }, 3000, "The row shows the level of the server")
	}

	// A refused change leaves the member as it was
	function test_aRefusedChangeKeepsTheLevel(){
		let context = createPage({})

		context.page.applyMemberPermissions("admin", [])
		context.apiClient.requestFailed("Access denied")
		context.apiClient.memberPermissionsUpdated()
		wait(50)

		compare(roleOf(context.page, "admin"), "Administrator")
	}

	// Without the set of the server there is nothing to make an administrator with
	function test_noAdministratorBeforeTheTree(){
		let apiClient = createTemporaryObject(apiClientComp, testCase)
		apiClient.members = [{"id": "plain", "name": "Plain", "organizationPermissions": []}]
		let stateManager = createTemporaryObject(stateManagerComp, testCase)
		let page = createTemporaryObject(pageComp, testCase.parent, {
			"apiClient": apiClient,
			"stateManager": stateManager,
			"model": {"m_id": "tenant", "m_ownerId": "owner", "m_creatorId": "", "m_currentUserId": "owner"}
		})
		tryVerify(function(){ return page.__findItemById("plain") !== null }, 3000)

		compare(page.__memberMenuItems("plain"), ["managePermissions"])
	}

	// The column holds the level, not a role of the page Roles
	function test_theColumnIsTheAccessLevel(){
		let context = createPage({})

		compare(context.page.columnNames[1], "Access level")
	}

	// Making an administrator says what the member gets and changes nothing before the yes
	function test_makeAdministratorAsksFirst(){
		createTemporaryObject(testDialogViewComp, testCase.parent)
		let context = createPage({})

		context.page.confirmMakeAdministrator("plain", "Plain")
		tryCompare(ModalDialogManager, "count", 1)
		tryVerify(function(){ return ModalDialogManager.topItem !== null })
		let dialog = ModalDialogManager.topItem
		verify(dialog.message.indexOf("\"Plain\" gets the 2 permission(s)") === 0, dialog.message)
		dialog.finished(Enums.no)
		compare(context.apiClient.sent.length, 0, "Not confirmed, nothing sent")

		ModalDialogManager.closeDialog()
		context.page.confirmMakeAdministrator("plain", "Plain")
		tryCompare(ModalDialogManager, "count", 1)
		tryVerify(function(){ return ModalDialogManager.topItem !== null })
		ModalDialogManager.topItem.finished(Enums.yes)
		compare(context.apiClient.sent.length, 1)
		compare(context.apiClient.sent[0].userId, "plain")
		compare(context.apiClient.sent[0].permissions, administratorPermissions)
	}

	// Making a member says how many permissions of the organization it loses
	function test_makeMemberAsksFirst(){
		createTemporaryObject(testDialogViewComp, testCase.parent)
		let context = createPage({})

		context.page.confirmMakeMember("special", "Special")
		tryCompare(ModalDialogManager, "count", 1)
		tryVerify(function(){ return ModalDialogManager.topItem !== null })
		let dialog = ModalDialogManager.topItem
		verify(dialog.message.indexOf("\"Special\" loses the 1 permission(s)") === 0, dialog.message)
		dialog.finished(Enums.yes)
		compare(context.apiClient.sent.length, 1)
		compare(context.apiClient.sent[0].userId, "special")
		compare(context.apiClient.sent[0].permissions, [])
	}

	// Without the set of the server there is no administrator to make, and nothing is asked
	function test_noConfirmationWithoutTheSetOfTheServer(){
		createTemporaryObject(testDialogViewComp, testCase.parent)
		let context = createPage({})
		context.apiClient.administratorOrganizationPermissions = []

		context.page.confirmMakeAdministrator("plain", "Plain")
		wait(50)
		compare(ModalDialogManager.count, 0)
		compare(context.apiClient.sent.length, 0)
	}

	// The window of the permissions of a member, opened and not loaded yet
	function openPermissions(userId, userName){
		createTemporaryObject(testDialogViewComp, testCase.parent)
		let context = createPage({})
		context.apiClient.permissionReads = []
		context.page.showMemberOrgPermissionsPopup({"id": userId, "name": userName, "organizationPermissions": ["/C"]})
		context.popup = findChild(context.page, "MemberPermissionsPopup")
		context.table = findChild(context.page, "MemberPermissionsTable")
		verify(context.popup.opened)
		return context
	}

	// Escape asks before the changes are lost, a second one goes back to them; without changes the window closes at once
	function test_escapeAsksAboutTheChangedPermissions(){
		let context = openPermissions("plain", "Plain")
		context.apiClient.givePermissions("tenant", "plain", ["/A"])
		verify(context.popup.isLoaded)
		compare(context.popup.changeCount, 0)

		context.table.checkAll()
		compare(context.popup.changeCount, 2, "Two permissions are given")
		verify(context.popup._tryEscape())
		verify(context.popup.isAskingToClose, "The question is asked")
		verify(context.popup._tryEscape())
		verify(!context.popup.isAskingToClose, "Escape goes back to the changes")
		wait(200)
		verify(context.popup.opened)
		compare(context.popup.changeCount, 2, "The changes are kept")

		context.popup._tryEscape()
		findChild(context.page, "MemberPermissionsDiscard").clicked()
		tryCompare(context.popup, "opened", false, 3000)
		compare(context.apiClient.sent.length, 0)

		context.page.showMemberOrgPermissionsPopup({"id": "plain", "name": "Plain"})
		context.apiClient.givePermissions("tenant", "plain", ["/A"])
		context.table.uncheckAll()
		compare(context.popup.changeCount, 1, "One permission is taken")
		context.table.applySelection(["/A"])
		context.popup.updateCounts()
		context.popup._tryEscape()
		tryCompare(context.popup, "opened", false, 3000, "Nothing changed, nothing asked")
	}

	// The permissions of another member never come into the window, and nothing is applied before its own are read
	function test_onlyThePermissionsOfTheMemberAreShown(){
		let context = openPermissions("plain", "Plain")
		compare(context.apiClient.permissionReads, [["tenant", "plain"]])
		context.popup.apply()
		compare(context.apiClient.sent.length, 0, "Not read, nothing to apply")
		verify(!findChild(context.page, "MemberPermissionsApply").enabled)

		context.apiClient.givePermissions("tenant", "admin", ["/A", "/B"])
		verify(!context.popup.isLoaded, "The answer about another member is not shown")
		compare(context.table.getCheckedIds(), [])
		compare(context.apiClient.permissionReads.length, 2, "The own ones are asked again")
		context.apiClient.givePermissions("other", "plain", ["/A", "/B"])
		verify(!context.popup.isLoaded, "Neither the ones of another organization")
		verify(context.popup.isLoadFailed)

		// The server knows better than the row: no permission is no permission
		context.apiClient.givePermissions("tenant", "plain", [])
		verify(context.popup.isLoaded)
		verify(!context.popup.isLoadFailed)
		compare(context.table.getCheckedIds(), [])

		// A later answer does not replace the ticks of the user
		context.table.checkAll()
		context.apiClient.givePermissions("tenant", "plain", [])
		compare(context.table.getCheckedIds(), ["/A", "/B", "/C"])

		// The change goes to the organization the window was opened in
		context.page.model = {"m_id": "next", "m_ownerId": "owner", "m_creatorId": "", "m_currentUserId": "owner"}
		context.popup.apply()
		compare(context.apiClient.sent, [{"tenantId": "tenant", "userId": "plain", "permissions": ["/A", "/B", "/C"]}])
	}

	function test_permissionsThatCannotBeReadAreNotApplied(){
		let context = openPermissions("plain", "Plain")
		context.apiClient.requestFailed("Access denied")
		verify(context.popup.isLoadFailed)
		verify(findChild(context.page, "MemberPermissionsLoadFailed").visible)
		context.popup.apply()
		compare(context.apiClient.sent.length, 0)
	}

	// One change at a time: the next waits for the answer, its ticks stay
	function test_aSecondChangeWaitsForTheFirst(){
		let context = createPage({})
		verify(context.page.applyMemberPermissions("plain", ["/A"], "Plain"))
		verify(!context.page.applyMemberPermissions("special", ["/B"], "Special"))
		compare(context.apiClient.sent.length, 1)
		context.apiClient.agree()
		verify(context.page.applyMemberPermissions("special", ["/B"], "Special"))
		compare(context.apiClient.sent.length, 2)
	}

	// The saved change is told by name; the name is kept only until the answer
	function test_theSavedMemberIsForgottenAfterTheAnswer(){
		let context = createPage({})

		context.page.applyMemberPermissions("plain", [], "Plain")
		compare(context.page.__pendingPermissionsUserName, "Plain")
		context.apiClient.agree()
		compare(context.page.__pendingPermissionsUserId, "")
		compare(context.page.__pendingPermissionsUserName, "")
	}
}
