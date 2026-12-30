import QtQuick 2.12
import QtTest 1.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0
import imtauthgui 1.0

TestCase {
	id: testCase

	name: "TenantMembersLevels"
	when: windowShown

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

			function hasAnyPermission(ids){ return canCreate && ids.indexOf("/OrganizationManagement/Members/Edit/Add") >= 0 }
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
			property var sent: []
			property var removedIds: []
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
			function fetchOrganizationPermissions(tenantId, userId){}
			function removeMember(tenantId, userId){
				removedIds.push(userId)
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

	Component {
		id: dialogViewComp

		DialogManagerView {
			anchors.fill: parent
		}
	}

	function cleanup(){
		while (ModalDialogManager.count > 0){
			ModalDialogManager.closeDialog()
		}
	}

	// The choice of the permissions stays open until the server has stored it
	function test_permissionsInDetail(){
		let context = createPage()
		ModalDialogManager.activeView = createTemporaryObject(dialogViewComp, testCase.parent)
		context.apiClient.organizationPermissions = [{"groupId": "Members", "groupName": "Members", "entries": [
			{"permissionId": administratorPermissions[0], "displayName": "View"},
			{"permissionId": administratorPermissions[1], "displayName": "Invite"}
		]}]

		context.page.showMemberPermissions(context.page.__findItemById("special").sourceData)
		let dialog = ModalDialogManager.topItem
		verify(dialog)
		tryVerify(function(){ return dialog.contentItem !== null })
		verify(!dialog.buttonIsEnabled(Enums.apply))

		context.apiClient.organizationPermissionsReceived()
		verify(dialog.buttonIsEnabled(Enums.apply))
		compare(dialog.contentItem.getCheckedIds(), [administratorPermissions[0]])

		findChild(dialog, "MemberPermissionsTable").checkAll()
		compare(dialog.contentItem.checkedCount, 2)
		// A later answer does not replace the choice
		context.apiClient.organizationPermissionsReceived()
		compare(dialog.contentItem.checkedCount, 2)

		dialog.finished(Enums.apply)
		compare(context.apiClient.sent.length, 1)
		dialog.finished(Enums.apply)
		compare(context.apiClient.sent.length, 1)

		context.apiClient.requestFailed("refused")
		compare(ModalDialogManager.topItem, dialog)
		compare(dialog.contentItem.checkedCount, 2)

		dialog.finished(Enums.apply)
		compare(context.apiClient.sent.length, 2)
		compare(context.apiClient.sent[1].permissions.length, 2)
		context.apiClient.agree()
		tryVerify(function(){ return ModalDialogManager.count === 0 })
	}

	function test_theQuestionNamesTheExcludedMembers_data(){
		return [
			{tag: "one", ids: ["plain"], title: "Exclude Member", names: "\"Plain\""},
			{tag: "several", ids: ["plain", "special"], title: "Exclude Members", names: "Plain, Special"},
			{tag: "many", ids: ["owner", "admin", "plain", "special", "external", "unknown", "other"], title: "Exclude Members", names: "Owner, Admin, Plain, Special, External and 2 more"}
		]
	}

	// The question tells who is excluded and what it means
	function test_theQuestionNamesTheExcludedMembers(data){
		let context = createPage({"canExcludeOrganizationMember": true})
		ModalDialogManager.activeView = createTemporaryObject(dialogViewComp, testCase.parent)

		context.page.confirmExcludeSelected(data.ids)
		let dialog = ModalDialogManager.topItem
		verify(dialog)
		compare(dialog.title, data.title)
		verify(dialog.message.indexOf(data.names) >= 0, dialog.message)
		verify(dialog.message.indexOf("comes back only with a new invitation") > 0, dialog.message)
		compare(context.apiClient.removedIds, [])

		dialog.finished(Enums.yes)
		compare(context.apiClient.removedIds, data.ids)
	}

	function test_whyNobodyIsExcluded_data(){
		return [
			{tag: "the owner", currentUserId: "owner", ids: ["owner"], text: "transfer the ownership"},
			{tag: "a member themselves", currentUserId: "plain", ids: ["plain"], text: "Leave organization"},
			{tag: "others", currentUserId: "plain", ids: ["owner", "external"], text: "cannot be excluded here"}
		]
	}

	function test_whyNobodyIsExcluded(data){
		let context = createPage()
		context.page.model = {"m_id": "tenant", "m_ownerId": "owner", "m_creatorId": "", "m_currentUserId": data.currentUserId}
		let told = context.page.__getExclusionRefusal(data.ids)
		verify(told.indexOf(data.text) >= 0, told)
	}

	function test_theTransferTellsWhatIsKept_data(){
		return [
			{tag: "the creator", creatorId: "owner", text: "As the creator"},
			{tag: "a member", creatorId: "", text: "You stay a member"}
		]
	}

	function test_theTransferTellsWhatIsKept(data){
		let context = createPage()
		ModalDialogManager.activeView = createTemporaryObject(dialogViewComp, testCase.parent)
		context.page.model = {"m_id": "tenant", "m_ownerId": "owner", "m_creatorId": data.creatorId, "m_currentUserId": "owner"}

		context.page.confirmTransferOwnership()
		verify(ModalDialogManager.topItem)
		verify(ModalDialogManager.topItem.message.indexOf(data.text) > 0, ModalDialogManager.topItem.message)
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
}
