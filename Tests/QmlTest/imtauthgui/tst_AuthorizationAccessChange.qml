import QtQuick 2.12
import QtTest 1.12
import Acf 1.0
import imtcontrols 1.0
import imtgui 1.0
import imtauthgui 1.0
import imtqmltest 1.0

// A change of the access of the session (granted or taken permissions) applies at once: the client reads its permissions again
TestCase {
	id: testCase

	name: "AuthorizationAccessChange"

	property int accessChangedCount: 0
	property var registeredCommands: []
	property var unregisteredCommands: []

	Connections {
		target: AuthorizationController

		function onAccessChanged(){
			testCase.accessChangedCount++
		}
	}

	Component {
		id: stateManagerComp

		TenantEditorStateManager {
			tenantData: QtObject {
				property string m_id: "t1"
				property var m_currentUserOrganizationPermissions: ["/OrganizationManagement/Connections/ViewCode"]
			}
		}
	}

	function onRegister(parameters){
		let commands = testCase.registeredCommands.slice()
		commands.push(parameters["Client"].gqlCommandId)
		testCase.registeredCommands = commands
	}

	function onUnregister(client){
		let commands = testCase.unregisteredCommands.slice()
		commands.push(client.gqlCommandId)
		testCase.unregisteredCommands = commands
	}

	function init(){
		GqlTestTransport.reset()
		testCase.accessChangedCount = 0
		testCase.registeredCommands = []
		testCase.unregisteredCommands = []
		Events.subscribeEvent("RegisterSubscription", testCase.onRegister)
		Events.subscribeEvent("UnregisterSubscription", testCase.onUnregister)
	}

	function cleanup(){
		Events.unSubscribeEvent("RegisterSubscription", testCase.onRegister)
		Events.unSubscribeEvent("UnregisterSubscription", testCase.onUnregister)
		AuthorizationController.logoutForce()
		GqlTestTransport.reset()
	}

	function signIn(){
		AuthorizationController.userTokenProvider.login = "user"
		AuthorizationController.userTokenProvider.userId = "user-id"
		AuthorizationController.userTokenProvider.accessToken = "token"
		AuthorizationController.userTokenProvider.refreshToken = "refresh"
		AuthorizationController.setAccessToken("token")
		AuthorizationController.userTokenProvider.permissions = ["/Old"]
	}

	function answerPermissions(permissions){
		GqlTestTransport.queueResponse("GetPermissions", JSON.stringify({"data": {"GetPermissions": {"permissions": permissions}}}))
	}

	function requestCount(commandId){
		return GqlTestTransport.requestedCommands().filter(function(command){ return command === commandId }).length
	}

	function test_signedInSessionWatchesItsAccess(){
		signIn()
		AuthorizationController.loggedIn()

		verify(testCase.registeredCommands.indexOf("OnAccessChanged") >= 0, "Registered: " + testCase.registeredCommands)

		AuthorizationController.logoutForce()
		verify(testCase.unregisteredCommands.indexOf("OnAccessChanged") >= 0, "Ended with the session: " + testCase.unregisteredCommands)
	}

	function test_changeReadsThePermissionsAgain_data(){
		return [
			{"tag": "the server tells a change", "signalName": "messageReceived", "permissions": "/Old;/Granted", "told": 1},
			{"tag": "the server tells a change of other access", "signalName": "messageReceived", "permissions": "/Old", "told": 1},
			{"tag": "changes missed while disconnected", "signalName": "refreshRequired", "permissions": "/Old;/Granted", "told": 1},
			// A reconnect with nothing changed rebuilds nothing
			{"tag": "reconnected, nothing changed", "signalName": "refreshRequired", "permissions": "/Old", "told": 0}
		]
	}

	function test_changeReadsThePermissionsAgain(data){
		signIn()
		answerPermissions(data.permissions)

		if (data.signalName === "messageReceived"){
			AuthorizationController.__accessSubscription.messageReceived(null)
		}
		else{
			AuthorizationController.__accessSubscription.refreshRequired()
		}

		tryVerify(function(){ return requestCount("GetPermissions") === 1 }, 3000)
		tryCompare(testCase, "accessChangedCount", data.told, 3000)
		wait(200)
		compare(testCase.accessChangedCount, data.told)
		compare(AuthorizationController.getPermissions(), data.permissions.split(";"), "The new permissions before it is told")
	}

	function test_noReadWithoutASession(){
		AuthorizationController.logoutForce()

		AuthorizationController.__accessSubscription.messageReceived(null)

		wait(200)
		compare(requestCount("GetPermissions"), 0)
		compare(testCase.accessChangedCount, 0)
	}

	function test_pendingPermissionReadEndsWithItsSession(){
		signIn()
		answerPermissions("/OldSession")
		GqlTestTransport.queueDelay("GetPermissions", 250)
		AuthorizationController.__accessSubscription.messageReceived(null)
		tryVerify(function(){ return requestCount("GetPermissions") === 1 })

		AuthorizationController.logoutForce()
		signIn()
		answerPermissions("/Current")
		AuthorizationController.__accessSubscription.messageReceived(null)
		tryCompare(testCase, "accessChangedCount", 1)
		wait(350)
		compare(AuthorizationController.getPermissions(), ["/Current"])
		compare(testCase.accessChangedCount, 1)
	}

	// The clients no longer list the organizations: the session watches its memberships, not the collection
	function test_organizationsAreNotWatchedAsACollection(){
		let previousTenantsEnabled = ApplicationInfoProvider.tenantsEnabled
		ApplicationInfoProvider.tenantsEnabled = false
		signIn()
		ApplicationInfoProvider.tenantsEnabled = true

		let registered = testCase.registeredCommands
		ApplicationInfoProvider.tenantsEnabled = previousTenantsEnabled
		verify(registered.indexOf("OnMembershipNotification") >= 0, "Registered: " + registered)
		compare(registered.indexOf("OnTenantsCollectionChanged"), -1)
	}

	// The installation may have no connection codes: the pages then do not offer to connect by a code
	function test_theConnectionCodesAreReadOnSignIn(){
		let previousTenantsEnabled = ApplicationInfoProvider.tenantsEnabled
		ApplicationInfoProvider.tenantsEnabled = true
		let stateManager = createTemporaryObject(stateManagerComp, testCase)
		verify(stateManager.canViewOrganizationConnectionCode)

		GqlTestTransport.queueResponse("GetConnectionCodeSettings", JSON.stringify({"data": {"GetConnectionCodeSettings": {"enabled": false}}}))
		signIn()
		AuthorizationController.loggedIn()
		tryCompare(AuthorizationController, "connectionCodesEnabled", false)
		verify(!stateManager.canViewOrganizationConnectionCode, "The permission alone shows no code")

		AuthorizationController.connectionCodesEnabled = true
		ApplicationInfoProvider.tenantsEnabled = previousTenantsEnabled
	}

	function membershipRemoved(tenantId, userId){
		let values = {"notificationType": "MembershipRemoved", "tenantId": tenantId, "userId": userId}
		let data = {
			"containsKey": function(key){ return values[key] !== undefined },
			"getData": function(key){ return values[key] }
		}
		AuthorizationController.__membershipSubscription.messageReceived(data)
	}

	// Notes the messages instead of showing them
	Component {
		id: popupContainerComp

		PopupContainer {
			property var messages: []

			function addMessage(type, text, autoClose, id){
				messages.push([type, text, autoClose])
			}
		}
	}

	function test_leavingTheCurrentOrganizationSwitchesToNone_data(){
		return [
			{"tag": "the user left the current organization", "tenantId": "org-1", "userId": "user-id", "switches": 1},
			{"tag": "another member left it", "tenantId": "org-1", "userId": "other-id", "switches": 0},
			{"tag": "the user left another organization", "tenantId": "org-2", "userId": "user-id", "switches": 0}
		]
	}

	// The token of the left organization is refused, also to select: the refresh opens the session without it
	function test_leavingTheCurrentOrganizationSwitchesToNone(data){
		signIn()
		AuthorizationController.currentTenantId = "org-1"
		GqlTestTransport.queueDelay("RefreshToken", 250)

		membershipRemoved(data.tenantId, data.userId)
		membershipRemoved(data.tenantId, data.userId)

		wait(50)
		compare(requestCount("RefreshToken"), data.switches)
		compare(requestCount("SelectTenant"), 0)
	}

	// Left or removed by the user: the session leaves it as well, only the notification is not told again
	function test_organizationClosedByTheUser(){
		signIn()
		AuthorizationController.currentTenantId = "org-1"
		GqlTestTransport.queueDelay("RefreshToken", 250)
		AuthorizationController.setOrganizationClosedByUser("org-1")

		membershipRemoved("org-1", "user-id")

		wait(50)
		compare(requestCount("RefreshToken"), 1)
		compare(AuthorizationController.organizationClosedByUser, "org-1")
		AuthorizationController.logoutForce()
		compare(AuthorizationController.organizationClosedByUser, "")
	}

	// The documents close with the organization: who had unsaved changes there is told that they are lost
	function test_theLostChangesAreTold_data(){
		return [
			{"tag": "nothing unsaved", "hasUnsavedWork": false, "type": "info", "autoClose": true, "told": "You are no longer a member of \"Alpha\". You work in your personal space now."},
			{"tag": "unsaved changes", "hasUnsavedWork": true, "type": "warning", "autoClose": false,
				"told": "You are no longer a member of \"Alpha\". You work in your personal space now. The changes you had not saved there are lost."}
		]
	}

	function test_theLostChangesAreTold(data){
		signIn()
		AuthorizationController.currentTenantId = "org-1"
		AuthorizationController.currentTenantName = "Alpha"
		let container = createTemporaryObject(popupContainerComp, testCase)
		let previous = PopupManager.popupContainer
		PopupManager.registerPopupContainer(container)
		let answer = function(request){ request.blocked = data.hasUnsavedWork }
		AuthorizationController.checkImplicitTenantSwitch.connect(answer)

		membershipRemoved("org-1", "user-id")

		AuthorizationController.checkImplicitTenantSwitch.disconnect(answer)
		PopupManager.registerPopupContainer(previous)
		compare(container.messages, [[data.type, data.told, data.autoClose]])
		AuthorizationController.logoutForce()
	}

	function test_whatIsToldAboutTheClosedOrganization_data(){
		return [
			{"tag": "refused", "closedByUser": "", "message": "", "isLeaving": true, "isRefused": true,
				"told": "The organization \"Alpha\" is no longer open to you. You work in your personal space now."},
			{"tag": "its notification told it", "closedByUser": "", "message": "", "isLeaving": true, "isRefused": false, "told": ""},
			{"tag": "left by the user", "closedByUser": "org-1", "message": "", "isLeaving": true, "isRefused": false, "told": ""},
			{"tag": "deactivated by the user, refused before the answer", "closedByUser": "org-1", "message": "Inactive now", "isLeaving": true, "isRefused": false,
				"told": "Inactive now"},
			{"tag": "deactivated by the user, told by a refresh", "closedByUser": "org-1", "message": "Inactive now", "isLeaving": false, "isRefused": false,
				"told": "Inactive now"}
		]
	}

	function test_whatIsToldAboutTheClosedOrganization(data){
		signIn()
		AuthorizationController.currentTenantId = "org-1"
		AuthorizationController.currentTenantName = "Alpha"
		AuthorizationController.setOrganizationClosedByUser(data.closedByUser, data.message)
		AuthorizationController.__tenantRemovalSwitchInProgress = data.isLeaving
		AuthorizationController.__organizationRefused = data.isRefused

		compare(AuthorizationController.__getClosedOrganizationMessage(), data.told)
		AuthorizationController.logoutForce()
	}
}
