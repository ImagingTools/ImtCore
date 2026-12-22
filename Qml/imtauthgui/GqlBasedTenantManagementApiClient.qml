// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtdocgui 1.0
import imtguigql 1.0
import imtauthTenantMembershipsSdl 1.0
import imtauthTenantsSdl 1.0
import imtbaseImtCollectionSdl 1.0
import imtbaseCollectionDocumentServiceSdl 1.0
import imtauthgui 1.0

/**
 * GqlBasedTenantManagementApiClient
 *
 * GQL/SDL implementation of the abstract TenantManagementApiClient contract.
 * Roles/Users/Groups are delegated to GqlBasedUserAdministrationApiClient
 * (shared with AdministrationView); everything else here is TenantEditor-only.
 *
 * Pages depend only on the abstract contract; the orchestrator (TenantEditor)
 * injects this concrete client.
 */
QtObject {
	id: root

	property string permissionPath: ""
	// =========================================================================
	// Configuration
	// =========================================================================

	property string productId: AuthorizationController.productId
	property string tenantId: AuthorizationController.currentTenantId
	property alias rolePermissionsTenantId: __userAdminObj.rolePermissionsTenantId
	// Path a link to a role opens, the role ID appended; set by the view hosting the organizations
	property alias roleNavigationPath: __userAdminObj.roleNavigationPath

	// =========================================================================
	// Abstract contract (must mirror TenantManagementApiClient.qml)
	// =========================================================================

	// --- Document services (concrete instances expose abstract managers) ---
	property alias roleObjectTypeId: __userAdminObj.roleObjectTypeId
	property alias groupObjectTypeId: __userAdminObj.groupObjectTypeId
	property alias userObjectTypeId: __userAdminObj.userObjectTypeId
	property alias nextUserIsExternal: __userAdminObj.nextUserIsExternal
	property string crossTenantMessageObjectTypeId: "CrossTenantMessage"

	readonly property alias roleDocumentManager: __userAdminObj.roleDocumentManager
	readonly property alias groupDocumentManager: __userAdminObj.groupDocumentManager
	readonly property alias userDocumentManager: __userAdminObj.userDocumentManager
	readonly property alias permissionsProvider: __userAdminObj.permissionsProvider

	signal invitationCreated()
	signal invitationRevoked(string invitationId)
	signal invitationResent(string invitationId)

	signal ownershipTransferred()
	signal memberRemoved(string userId)

	signal roleCreated()
	signal rolesRemoved()
	signal roleUpdated(string roleId)
	signal roleDataReceived(var data)

	signal groupCreated()
	signal groupsRemoved()
	signal groupUpdated(string groupId)
	signal groupDataReceived(var data)

	signal userCreated()
	signal usersRemoved()
	signal userUpdated(string userId)
	signal userDataReceived(var data)


	signal requestFailed(string message)

	// --- Real-time membership subscription notifications ---
	signal subscriptionInvitationReceived(string tenantId, string tenantName, string role)
	signal subscriptionInvitationAccepted(string tenantId, string membershipId)
	signal subscriptionInvitationRejected(string tenantId, string membershipId)
	signal subscriptionOwnershipTransferred(string tenantId)
	signal subscriptionMembershipRoleChanged(string tenantId, string userId, string role)
	signal subscriptionMembershipRemoved(string tenantId, string userId)

	signal crossTenantMessageSent(string messageId)
	signal crossTenantMessageStatusUpdated(string messageId)
	signal crossTenantMessagesReceived(var messages)
	signal orderRequestConfirmed(string requestId)
	signal orderRequestRejected(string requestId)
	signal orderRequestStatusUpdated(string requestId)
	signal orderRequestsReceived(var orderRequests)
	signal auditMessagesReceived(string logType, var messages, int totalCount)
	signal auditMessagesFailed(string logType, string errorMessage)

	// Roles/Users/Groups document services, editors and permissions - shared with AdministrationView.
	property GqlBasedUserAdministrationApiClient __userAdmin: GqlBasedUserAdministrationApiClient {
		id: __userAdminObj
		productId: root.productId
		tenantId: root.tenantId
		roleNavigationPath: ""
	}

	property Connections __userAdminConnections: Connections {
		target: root.__userAdmin

		function onRequestFailed(message) { root.requestFailed(message) }
		function onRoleCreated() { root.roleCreated() }
		function onRolesRemoved() { root.rolesRemoved() }
		function onRoleUpdated(roleId) { root.roleUpdated(roleId) }
		function onRoleDataReceived(data) { root.roleDataReceived(data) }
		function onGroupCreated() { root.groupCreated() }
		function onGroupsRemoved() { root.groupsRemoved() }
		function onGroupUpdated(groupId) { root.groupUpdated(groupId) }
		function onGroupDataReceived(data) { root.groupDataReceived(data) }
		function onUsersRemoved() { root.usersRemoved() }
		function onUserUpdated(userId) { root.userUpdated(userId) }
		function onUserDataReceived(data) { root.userDataReceived(data) }
		function onAllPermissionsReceived() { root.allPermissionsReceived() }
		function onTenantPermissionsReceived() { root.tenantPermissionsReceived() }
		function onOrganizationPermissionsReceived() { root.organizationPermissionsReceived() }
	}

	function __refreshDataProvider(provider) {
		if (!provider)
			return
		if (provider.refetch)
			provider.refetch()
		else if (provider.fetch)
			provider.fetch("")
	}

	// --- Relay membership notifications from AuthorizationController to local signals ---
	property Connections __membershipNotificationRelay: Connections {
		target: AuthorizationController

		function onTenantInvitationReceived(tenantId, tenantName, role) {
			root.subscriptionInvitationReceived(tenantId, tenantName, role)
		}
		function onTenantInvitationAccepted(tenantId, membershipId) {
			root.subscriptionInvitationAccepted(tenantId, membershipId)
		}
		function onTenantInvitationRejected(tenantId, membershipId) {
			root.subscriptionInvitationRejected(tenantId, membershipId)
		}
		function onTenantOwnershipTransferred(tenantId) {
			root.subscriptionOwnershipTransferred(tenantId)
		}
		function onTenantMembershipRoleChanged(tenantId, userId, role) {
			root.subscriptionMembershipRoleChanged(tenantId, userId, role)
		}
		function onTenantMembershipRemoved(tenantId, userId) {
			root.subscriptionMembershipRemoved(tenantId, userId)
		}
		function onMembershipNotificationsResumed() {
			root.__subscriptionsResumedTimer.restart()
		}
	}

	// --- Real-time cross-tenant message subscription notifications ---
	signal subscriptionCrossTenantMessageReceived(var notification)
	signal subscriptionCrossTenantMessageStatusChanged(var notification)
	signal subscriptionConnectionCodesChanged(var notification)

	// Notifications were lost while the connection was down: the tenant views re-read their data.
	signal subscriptionsResumed()

	// The three notification sources resume together after a reconnect; one refresh is enough.
	property Timer __subscriptionsResumedTimer: Timer {
		interval: 0
		repeat: false
		onTriggered: {
			root.subscriptionsResumed()
		}
	}

	// --- Subscription client for cross-tenant message notifications ---
	property SubscriptionClient __crossTenantMessageSubscription: SubscriptionClient {
		gqlCommandId: "OnCrossTenantMessageNotification"

		function getHeaders() { return {} }

		onMessageReceived: {
			if (!data) return
			var notificationType = ""
			if (data.containsKey("notificationType"))
				notificationType = data.getData("notificationType")

			var notification = {
				"messageId": data.containsKey("messageId") ? data.getData("messageId") : "",
				"sourceTenantId": data.containsKey("sourceTenantId") ? data.getData("sourceTenantId") : "",
				"targetTenantId": data.containsKey("targetTenantId") ? data.getData("targetTenantId") : "",
				"contractId": data.containsKey("contractId") ? data.getData("contractId") : "",
				"messageType": data.containsKey("messageType") ? data.getData("messageType") : "",
				"status": data.containsKey("status") ? data.getData("status") : "",
				"tenantName": data.containsKey("tenantName") ? data.getData("tenantName") : ""
			}

			// The notification center keeps the message for the owner; here only the state of the views follows
			if (notificationType === "MessageReceived" || notificationType === 0) {
				root.subscriptionCrossTenantMessageReceived(notification)
			} else if (notificationType === "MessageStatusChanged" || notificationType === 1) {
				root.subscriptionCrossTenantMessageStatusChanged(notification)
			}
		}

		onRefreshRequired: {
			root.__subscriptionsResumedTimer.restart()
		}
	}

	property SubscriptionClient __connectionCodesSubscription: SubscriptionClient {
		gqlCommandId: "OnOrganizationConnectionsChanged"

		function getHeaders() { return {} }

		onMessageReceived: {
			if (!data) return
			var notification = {
				"tenantId": data.containsKey("tenantId") ? data.getData("tenantId") : ""
			}

			// The notification center tells the owners; here every session of the organization follows the change
			root.subscriptionConnectionCodesChanged(notification)
		}

		onRefreshRequired: {
			root.__subscriptionsResumedTimer.restart()
		}
	}

	// =========================================================================
	// GQL implementation
	// =========================================================================

	// --- Members, a portion at a time ---
	// One sender a request, so every answer reaches the callback of its own request
	property Component __organizationMembersRequestComp: Component {
		GqlSdlRequestSender {
			id: membersSender
			permissionPath: root.permissionPath
			gqlCommandId: ImtauthTenantMembershipsSdlCommandIds.s_getOrganizationMembers

			property var callback: null

			function complete(data, errorText) {
				var done = membersSender.callback
				if (!done)
					return
				membersSender.callback = null
				membersSender.destroy()
				done(data, errorText)
			}

			function onResult(data) {
				if (!data || data.errorMessage) {
					membersSender.complete(null, data && data.errorMessage ? data.errorMessage : qsTr("Could not load the members"))
					return
				}
				membersSender.complete({"rows": data.rows || [], "totalCount": data.totalCount || 0}, "")
			}

			function onError(message, type) {
				membersSender.complete(null, message || qsTr("Could not load the members"))
			}

			onFinished: {
				if (status < 0)
					membersSender.complete(null, qsTr("Could not load the members"))
			}
		}
	}
	property Component __organizationMembersInputComp: Component { GetOrganizationMembersInput {} }

	function fetchOrganizationMemberPage(tenantId, request, callback) {
		var sender = root.__organizationMembersRequestComp.createObject(root, {"callback": callback})
		if (!sender) {
			callback(null, qsTr("Could not load the members"))
			return
		}
		var input = root.__organizationMembersInputComp.createObject(root)
		// Every field is sent: an optional number left out would go as 0
		input.fromObject({"tenantId": tenantId, "text": request.text || "", "membersOnly": request.membersOnly === true,
						  "userIds": request.userIds || [], "offset": request.offset || 0, "count": request.count >= 0 ? request.count : 1})
		sender.send(input)
		input.destroy()
	}

	// --- Leaving and removing the organization ---
	// One sender a request: the answer reaches the callback of its own request once
	property Component __organizationCommandComp: Component {
		GqlSdlRequestSender {
			id: commandSender
			permissionPath: root.permissionPath
			requestType: 1

			property var callback: null
			property string failureText: ""

			function complete(errorText) {
				var done = commandSender.callback
				if (!done)
					return
				commandSender.callback = null
				commandSender.destroy()
				done(errorText)
			}

			function onResult(data) {
				if (!data) {
					commandSender.complete(commandSender.failureText)
					return
				}
				if (data.errorMessage) {
					commandSender.complete(data.errorMessage)
					return
				}
				if (commandSender.gqlCommandId !== ImtauthTenantMembershipsSdlCommandIds.s_findMembership) {
					commandSender.complete(data.success ? "" : commandSender.failureText)
					return
				}

				// The membership of the user is found: it is removed next, and that answer reaches the callback
				var done = commandSender.callback
				var failureText = commandSender.failureText
				commandSender.callback = null
				commandSender.destroy()
				root.__removeMembership(data.membership ? data.membership.id || "" : "", done, failureText)
			}

			function onError(message, type) {
				commandSender.complete(message || commandSender.failureText)
			}

			onFinished: {
				if (status < 0)
					commandSender.complete(commandSender.failureText)
			}
		}
	}
	property Component __findMembershipInputComp: Component { FindMembershipInput {} }
	property Component __removeMembershipInputComp: Component { RemoveMembershipInput {} }
	property Component __removeElementsInputComp: Component { RemoveElementsInput {} }

	function __sendOrganizationCommand(commandId, input, callback, failureText) {
		var sender = root.__organizationCommandComp.createObject(root, {"gqlCommandId": commandId, "callback": callback, "failureText": failureText})
		if (!sender) {
			input.destroy()
			callback(failureText)
			return
		}
		sender.send(input)
		input.destroy()
	}

	function __removeMembership(membershipId, callback, failureText) {
		if (!callback)
			return
		if (membershipId === "") {
			callback(qsTr("You are not a member of this organization"))
			return
		}
		var input = root.__removeMembershipInputComp.createObject(root, {"m_membershipId": membershipId})
		root.__sendOrganizationCommand(ImtauthTenantMembershipsSdlCommandIds.s_removeMembership, input, callback, failureText)
	}

	function leaveOrganization(tenantId, callback) {
		var input = root.__findMembershipInputComp.createObject(root, {"m_userId": AuthorizationController.userTokenProvider.userId, "m_tenantId": tenantId})
		root.__sendOrganizationCommand(ImtauthTenantMembershipsSdlCommandIds.s_findMembership, input, callback, qsTr("Could not leave the organization"))
	}

	function removeOrganization(tenantId, callback) {
		var input = root.__removeElementsInputComp.createObject(root, {"m_collectionId": "Tenants"})
		input.m_elementIds = [tenantId]
		root.__sendOrganizationCommand(ImtbaseImtCollectionSdlCommandIds.s_removeElements, input, callback, qsTr("Could not remove the organization"))
	}

	// --- Invitations ---
	property CreateTenantInvitationInput __createInvitationInput: CreateTenantInvitationInput {}
	property GqlSdlRequestSender __createInvitationSender: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		requestType: 1
		gqlCommandId: ImtauthTenantMembershipsSdlCommandIds.s_createTenantInvitation

		sdlObjectComp: Component {
			CreateTenantInvitationPayload {
				onFinished: {
					if (m_errorMessage && m_errorMessage !== "") {
						PopupManager.addErrorMessage(m_errorMessage, true)
						root.requestFailed(m_errorMessage)
					} else {
						root.invitationCreated()
					}
				}
			}
		}
	}

	property RevokeTenantInvitationInput __revokeInvitationInput: RevokeTenantInvitationInput {}
	property GqlSdlRequestSender __revokeInvitationSender: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		requestType: 1
		gqlCommandId: ImtauthTenantMembershipsSdlCommandIds.s_revokeTenantInvitation

		sdlObjectComp: Component {
			RevokeTenantInvitationPayload {
				onFinished: {
					if (m_errorMessage && m_errorMessage !== "") {
						PopupManager.addErrorMessage(m_errorMessage, true)
						root.requestFailed(m_errorMessage)
					} else {
						root.invitationRevoked(root.__revokeInvitationInput.m_invitationId)
					}
				}
			}
		}
	}

	property ResendTenantInvitationInput __resendInvitationInput: ResendTenantInvitationInput {}
	property GqlSdlRequestSender __resendInvitationSender: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		requestType: 1
		gqlCommandId: ImtauthTenantMembershipsSdlCommandIds.s_resendTenantInvitation

		sdlObjectComp: Component {
			ResendTenantInvitationPayload {
				onFinished: {
					if (m_errorMessage && m_errorMessage !== "") {
						PopupManager.addErrorMessage(m_errorMessage, true)
						root.requestFailed(m_errorMessage)
					} else {
						PopupManager.addSuccessMessage(qsTr("Invitation resent"), true)
						root.invitationResent(root.__resendInvitationInput.m_invitationId)
					}
				}
			}
		}
	}

	property TransferTenantOwnershipInput __transferOwnershipInput: TransferTenantOwnershipInput {}
	property GqlSdlRequestSender __transferOwnershipSender: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		requestType: 1
		gqlCommandId: ImtauthTenantMembershipsSdlCommandIds.s_transferTenantOwnership

		sdlObjectComp: Component {
			TransferTenantOwnershipPayload {
				onFinished: {
					if (m_errorMessage && m_errorMessage !== "") {
						PopupManager.addErrorMessage(m_errorMessage, true)
						root.requestFailed(m_errorMessage)
					} else {
						root.ownershipTransferred()
					}
				}
			}
		}
	}

	property AddMembershipInput __addMembershipInput: AddMembershipInput {}
	property GqlSdlRequestSender __addMembershipSender: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		requestType: 1
		gqlCommandId: ImtauthTenantMembershipsSdlCommandIds.s_addMembership

		sdlObjectComp: Component {
			AddMembershipPayload {
				onFinished: {
					if (m_errorMessage && m_errorMessage !== "") {
						PopupManager.addErrorMessage(m_errorMessage, true)
						root.requestFailed(m_errorMessage)
					} else {
						root.userCreated()
					}
				}
			}
		}
	}

	property RemoveElementsInput __removeUserInput: RemoveElementsInput {}
	property GqlSdlRequestSender __removeUserSender: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		requestType: 1
		gqlCommandId: ImtbaseImtCollectionSdlCommandIds.s_removeElements

		sdlObjectComp: Component {
			RemoveElementsPayload {
				onFinished: { root.usersRemoved() }
			}
		}
	}

	// =========================================================================
	// Public methods (override the abstract stubs)
	// =========================================================================

	function createInvitation(tenantId, userId) {
		root.__createInvitationInput.m_tenantId = tenantId || ""
		root.__createInvitationInput.m_userId = userId || ""
		root.__createInvitationSender.send(root.__createInvitationInput)
	}

	function revokeInvitation(invitationId) {
		root.__revokeInvitationInput.m_invitationId = invitationId || ""
		root.__revokeInvitationSender.send(root.__revokeInvitationInput)
	}

	function resendInvitation(invitationId) {
		root.__resendInvitationInput.m_invitationId = invitationId || ""
		root.__resendInvitationSender.send(root.__resendInvitationInput)
	}

	function transferOwnership(tenantId, newOwnerId) {
		root.__transferOwnershipInput.m_tenantId = tenantId || ""
		root.__transferOwnershipInput.m_newOwnerId = newOwnerId || ""
		root.__transferOwnershipSender.send(root.__transferOwnershipInput)
	}

	function setMemberOrganizationPermissionsByUser(tenantId, userId, permissions) {
		root.__pendingOrgPermsUserId = userId || ""
		root.__pendingOrgPermsList = permissions || []
		root.__findMembershipForOrgPermsInput.m_userId = userId
		root.__findMembershipForOrgPermsInput.m_tenantId = tenantId
		root.__findMembershipForOrgPermsSender.send(root.__findMembershipForOrgPermsInput)
	}

	// pending for chaining find -> set org perms
	property string __pendingOrgPermsUserId: ""
	property var __pendingOrgPermsList: null

	function setMemberOrganizationPermissions(membershipId, permissionsList) {
		root.__updateMembershipPermissionsInput.m_membershipId = membershipId || ""
		// permissionsList should be array of strings
		// The SDL input expects list, set it
		root.__updateMembershipPermissionsInput.m_permissions = permissionsList || []
		root.__updateMembershipPermissionsSender.send(root.__updateMembershipPermissionsInput)
	}

	// Members are removed one after another: the requests share one input, and memberRemoved names the removed user.
	property var __removeMemberQueue: []
	property string __removingMemberUserId: ""

	function removeMember(tenantId, userId) {
		root.__removeMemberQueue.push({"tenantId": tenantId, "userId": userId})
		if (root.__removingMemberUserId === "") {
			root.__removeNextMember()
		}
	}

	function __removeNextMember() {
		if (root.__removeMemberQueue.length === 0) {
			root.__removingMemberUserId = ""
			return
		}

		let next = root.__removeMemberQueue.shift()
		root.__removingMemberUserId = next.userId

		// First find the membership to get its ID, then remove it
		root.__findMembershipForRemoveInput.m_userId = next.userId
		root.__findMembershipForRemoveInput.m_tenantId = next.tenantId
		root.__findMembershipForRemoveSender.send(root.__findMembershipForRemoveInput)
	}

	function removeRoles(roleIds) {
		__userAdmin.removeRoles(roleIds)
	}

	function removeGroups(groupIds) {
		__userAdmin.removeGroups(groupIds)
	}

	// --- Internal parse helpers ---

	property FindMembershipInput __findMembershipForRemoveInput: FindMembershipInput {}
	property GqlSdlRequestSender __findMembershipForRemoveSender: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		gqlCommandId: ImtauthTenantMembershipsSdlCommandIds.s_findMembership

		sdlObjectComp: Component {
			FindMembershipPayload {
				onFinished: {
					if (m_errorMessage && m_errorMessage !== "") {
						PopupManager.addErrorMessage(m_errorMessage, true)
						root.requestFailed(m_errorMessage)
						root.__removeNextMember()
					} else if (m_membership && m_membership.m_id) {
						root.__removeMembershipInput.m_membershipId = m_membership.m_id
						root.__removeMembershipSender.send(root.__removeMembershipInput)
					} else {
						root.__removeNextMember()
					}
				}
			}
		}

		function onError(message, type) {
			PopupManager.addErrorMessage(message, true)
			root.requestFailed(message)
			root.__removeNextMember()
		}
	}

	property FindMembershipInput __findMembershipForOrgPermsInput: FindMembershipInput {}
	property GqlSdlRequestSender __findMembershipForOrgPermsSender: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		gqlCommandId: ImtauthTenantMembershipsSdlCommandIds.s_findMembership

		sdlObjectComp: Component {
			FindMembershipPayload {
				onFinished: {
					if (m_errorMessage && m_errorMessage !== "") {
						PopupManager.addErrorMessage(m_errorMessage, true)
						root.requestFailed(m_errorMessage)
					} else if (root.__pendingOrgPermsUserId && root.__pendingOrgPermsList !== null && m_membership && m_membership.m_id
							// The permissions waiting are of the member asked last: another membership does not get them
							&& m_membership.m_userId === root.__pendingOrgPermsUserId
							&& m_membership.m_tenantId === root.__findMembershipForOrgPermsInput.m_tenantId) {
						root.setMemberOrganizationPermissions(m_membership.m_id, root.__pendingOrgPermsList)
						root.__pendingOrgPermsUserId = ""
						root.__pendingOrgPermsList = null
					} else {
						var notSavedMessage = qsTr("The permissions were not saved: the membership was not found")
						PopupManager.addErrorMessage(notSavedMessage, true)
						root.requestFailed(notSavedMessage)
					}
				}
			}
		}

		function onError(message, type) {
			PopupManager.addErrorMessage(message, true)
			root.requestFailed(message)
		}
	}

	// Support updating org permissions on a specific membership
	property UpdateMembershipPermissionsInput __updateMembershipPermissionsInput: UpdateMembershipPermissionsInput {}
	property GqlSdlRequestSender __updateMembershipPermissionsSender: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		requestType: 1
		gqlCommandId: ImtauthTenantMembershipsSdlCommandIds.s_updateMembershipPermissions

		sdlObjectComp: Component {
			UpdateMembershipPermissionsPayload {
				onFinished: {
					if (m_errorMessage && m_errorMessage !== "") {
						PopupManager.addErrorMessage(m_errorMessage, true)
						root.requestFailed(m_errorMessage)
					} else {
						root.memberPermissionsUpdated()
					}
				}
			}
		}

		function onError(message, type) {
			PopupManager.addErrorMessage(message, true)
			root.requestFailed(message)
		}
	}
	signal memberPermissionsUpdated()

	property RemoveMembershipInput __removeMembershipInput: RemoveMembershipInput {}
	property GqlSdlRequestSender __removeMembershipSender: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		requestType: 1
		gqlCommandId: ImtauthTenantMembershipsSdlCommandIds.s_removeMembership

		sdlObjectComp: Component {
			RemoveMembershipPayload {
				onFinished: {
					if (m_errorMessage && m_errorMessage !== "") {
						PopupManager.addErrorMessage(m_errorMessage, true)
						root.requestFailed(m_errorMessage)
					} else {
						root.memberRemoved(root.__removingMemberUserId)
					}
					root.__removeNextMember()
				}
			}
		}

		function onError(message, type) {
			PopupManager.addErrorMessage(message, true)
			root.requestFailed(message)
			root.__removeNextMember()
		}
	}

	// =========================================================================
	// Permissions (delegated to __userAdmin's GqlBasedPermissionsProvider)
	// =========================================================================

	property alias allPermissions: __userAdminObj.allPermissions
	signal allPermissionsReceived()

	property alias tenantPermissions: __userAdminObj.tenantPermissions
	signal tenantPermissionsReceived()

	property alias organizationPermissions: __userAdminObj.organizationPermissions
	property alias memberOrganizationPermissions: __userAdminObj.memberOrganizationPermissions
	property alias memberOrganizationPermissionsUserId: __userAdminObj.memberOrganizationPermissionsUserId
	property alias memberOrganizationPermissionsTenantId: __userAdminObj.memberOrganizationPermissionsTenantId
	property alias administratorOrganizationPermissions: __userAdminObj.administratorOrganizationPermissions
	signal organizationPermissionsReceived()

	function setRolePermissionsTenantId(tenantId) {
		__userAdmin.setRolePermissionsTenantId(tenantId)
	}

	function fetchAllPermissions() {
		__userAdmin.fetchAllPermissions()
	}

	function fetchTenantPermissions(tenantId) {
		__userAdmin.fetchTenantPermissions(tenantId)
	}

	function invalidateTenantPermissions() {
		__userAdmin.invalidateTenantPermissions()
	}

	function fetchOrganizationPermissions(tenantId, userId) {
		__userAdmin.fetchOrganizationPermissions(tenantId, userId)
	}

	// =========================================================================
	// Connection Code, Connection Requests, Connections: the address book
	// =========================================================================

	// --- Signals ---
	signal connectionCodeReceived(string code, bool allowByCode)
	signal connectionCodeRegenerated(string newCode)
	signal allowConnectionsByCodeChanged(bool allow)
	signal connectionRequestCreated(string requestId)
	signal connectionRequestError(string errorMessage)
	signal connectionRequestApproved(string connectionId)
	signal connectionRequestRejected()
	signal connectionRequestCanceled()
	signal connectionRemoved(string connectionId)

	// --- Connection Code ---
	property GetConnectionCodeInput __getConnectionCodeInput: GetConnectionCodeInput {}
	property GqlSdlRequestSender __getConnectionCodeSender: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		gqlCommandId: ImtauthTenantsSdlCommandIds.s_getConnectionCode
		sdlObjectComp: Component {
			GetConnectionCodePayload {
				onFinished: {
					if (m_errorMessage && m_errorMessage !== "") {
						root.requestFailed(m_errorMessage)
					} else {
						var cc = m_connectionCode
						root.connectionCodeReceived(
							cc ? cc.m_connectionCode || "" : "",
							cc ? cc.m_allowConnectionsByCode !== false : true)
					}
				}
			}
		}
	}

	property RegenerateConnectionCodeInput __regenerateConnectionCodeInput: RegenerateConnectionCodeInput {}
	property GqlSdlRequestSender __regenerateConnectionCodeSender: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		requestType: 1
		gqlCommandId: ImtauthTenantsSdlCommandIds.s_regenerateConnectionCode
		sdlObjectComp: Component {
			RegenerateConnectionCodePayload {
				onFinished: {
					if (m_errorMessage && m_errorMessage !== "") {
						root.requestFailed(m_errorMessage)
					} else {
						root.connectionCodeRegenerated(m_connectionCode || "")
					}
				}
			}
		}
	}

	property SetAllowConnectionsByCodeInput __setAllowConnectionsByCodeInput: SetAllowConnectionsByCodeInput {}
	property GqlSdlRequestSender __setAllowConnectionsByCodeSender: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		requestType: 1
		gqlCommandId: ImtauthTenantsSdlCommandIds.s_setAllowConnectionsByCode
		sdlObjectComp: Component {
			SetAllowConnectionsByCodePayload {
				onFinished: {
					if (m_errorMessage && m_errorMessage !== "") {
						root.requestFailed(m_errorMessage)
					} else {
						root.allowConnectionsByCodeChanged(root.__setAllowConnectionsByCodeInput.m_allow)
					}
				}
			}
		}
	}

	function getConnectionCode(tenantId) {
		root.__getConnectionCodeInput.m_tenantId = tenantId || root.tenantId || ""
		root.__getConnectionCodeSender.send(root.__getConnectionCodeInput)
	}

	function regenerateConnectionCode(tenantId) {
		root.__regenerateConnectionCodeInput.m_tenantId = tenantId || root.tenantId || ""
		root.__regenerateConnectionCodeSender.send(root.__regenerateConnectionCodeInput)
	}

	function setAllowConnectionsByCode(tenantId, allow) {
		root.__setAllowConnectionsByCodeInput.m_tenantId = tenantId || root.tenantId || ""
		root.__setAllowConnectionsByCodeInput.m_allow = allow
		root.__setAllowConnectionsByCodeSender.send(root.__setAllowConnectionsByCodeInput)
	}

	// --- Connection Requests ---
	property CreateConnectionRequestInput __createConnectionRequestInput: CreateConnectionRequestInput {}
	property GqlSdlRequestSender __createConnectionRequestSender: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		requestType: 1
		gqlCommandId: ImtauthTenantsSdlCommandIds.s_createConnectionRequest
		sdlObjectComp: Component {
			CreateConnectionRequestPayload {
				onFinished: {
					if (m_errorMessage && m_errorMessage !== "") {
						root.connectionRequestError(m_errorMessage)
					} else {
						root.connectionRequestCreated(m_requestId || "")
					}
				}
			}
		}
	}

	property ApproveConnectionRequestInput __approveConnectionRequestInput: ApproveConnectionRequestInput {}
	property GqlSdlRequestSender __approveConnectionRequestSender: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		requestType: 1
		gqlCommandId: ImtauthTenantsSdlCommandIds.s_approveConnectionRequest
		sdlObjectComp: Component {
			ApproveConnectionRequestPayload {
				onFinished: {
					if (m_errorMessage && m_errorMessage !== "") {
							root.connectionRequestError(m_errorMessage)
						root.requestFailed(m_errorMessage)
					} else {
						root.connectionRequestApproved(m_connectionId || "")
					}
				}
			}
		}
	}

	property RejectConnectionRequestInput __rejectConnectionRequestInput: RejectConnectionRequestInput {}
	property GqlSdlRequestSender __rejectConnectionRequestSender: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		requestType: 1
		gqlCommandId: ImtauthTenantsSdlCommandIds.s_rejectConnectionRequest
		sdlObjectComp: Component {
			RejectConnectionRequestPayload {
				onFinished: {
					if (m_errorMessage && m_errorMessage !== "") {
						root.requestFailed(m_errorMessage)
					} else {
						root.connectionRequestRejected()
					}
				}
			}
		}
	}

	property CancelConnectionRequestInput __cancelConnectionRequestInput: CancelConnectionRequestInput {}
	property GqlSdlRequestSender __cancelConnectionRequestSender: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		requestType: 1
		gqlCommandId: ImtauthTenantsSdlCommandIds.s_cancelConnectionRequest
		sdlObjectComp: Component {
			CancelConnectionRequestPayload {
				onFinished: {
					if (m_errorMessage && m_errorMessage !== "") {
						root.requestFailed(m_errorMessage)
					} else {
						root.connectionRequestCanceled()
					}
				}
			}
		}
	}

	// --- Address book, a portion at a time ---
	// One sender a request, so every answer reaches the callback of its own request
	property Component __addressBookRequestComp: Component {
		GqlSdlRequestSender {
			id: addressBookSender
			permissionPath: root.permissionPath
			gqlCommandId: ImtauthTenantsSdlCommandIds.s_getAddressBook

			property var callback: null

			function complete(data, errorText) {
				var done = addressBookSender.callback
				if (!done)
					return
				addressBookSender.callback = null
				addressBookSender.destroy()
				done(data, errorText)
			}

			function onResult(data) {
				if (!data || data.errorMessage) {
					addressBookSender.complete(null, data && data.errorMessage ? data.errorMessage : qsTr("Could not load the address book"))
					return
				}
				addressBookSender.complete({"entries": data.entries || [], "totalCount": data.totalCount || 0,
											"incomingRequestCount": data.incomingRequestCount || 0}, "")
			}

			function onError(message, type) {
				addressBookSender.complete(null, message || qsTr("Could not load the address book"))
			}

			onFinished: {
				if (status < 0)
					addressBookSender.complete(null, qsTr("Could not load the address book"))
			}
		}
	}
	property Component __addressBookInputComp: Component { GetAddressBookInput {} }

	function fetchAddressBookPage(tenantId, request, callback) {
		var sender = root.__addressBookRequestComp.createObject(root, {"callback": callback})
		if (!sender) {
			callback(null, qsTr("Could not load the address book"))
			return
		}
		var input = root.__addressBookInputComp.createObject(root)
		// Every field is sent: an optional number left out would go as 0
		input.fromObject({"tenantId": tenantId || root.tenantId || "", "text": request.text || "", "partnerIds": request.partnerIds || [],
						  "offset": request.offset || 0, "count": request.count >= 0 ? request.count : 1})
		sender.send(input)
		input.destroy()
	}

	// By the connection code of the organization, or to an organization found in the directory
	function createConnectionRequest(sourceTenantId, connectionCode, message, targetTenantId) {
		root.__createConnectionRequestInput.m_sourceTenantId = sourceTenantId || root.tenantId || ""
		root.__createConnectionRequestInput.m_message = message || ""
		// The input is reused: the way of an earlier request is dropped
		if (targetTenantId && targetTenantId !== "") {
			root.__createConnectionRequestInput.m_targetTenantId = targetTenantId
			root.__createConnectionRequestInput.removeConnectionCode()
		}
		else {
			root.__createConnectionRequestInput.m_connectionCode = connectionCode || ""
			root.__createConnectionRequestInput.removeTargetTenantId()
		}
		root.__createConnectionRequestSender.send(root.__createConnectionRequestInput)
	}

	function approveConnectionRequest(requestId, tenantId) {
		root.__approveConnectionRequestInput.m_requestId = requestId || ""
		root.__approveConnectionRequestInput.m_tenantId = tenantId || root.tenantId || ""
		root.__approveConnectionRequestSender.send(root.__approveConnectionRequestInput)
	}

	function rejectConnectionRequest(requestId, tenantId) {
		root.__rejectConnectionRequestInput.m_requestId = requestId || ""
		root.__rejectConnectionRequestInput.m_tenantId = tenantId || root.tenantId || ""
		root.__rejectConnectionRequestSender.send(root.__rejectConnectionRequestInput)
	}

	function cancelConnectionRequest(requestId, tenantId) {
		root.__cancelConnectionRequestInput.m_requestId = requestId || ""
		root.__cancelConnectionRequestInput.m_tenantId = tenantId || root.tenantId || ""
		root.__cancelConnectionRequestSender.send(root.__cancelConnectionRequestInput)
	}

	// --- Connections ---
	property RemoveConnectionInput __removeConnectionInput: RemoveConnectionInput {}
	property GqlSdlRequestSender __removeConnectionSender: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		requestType: 1
		gqlCommandId: ImtauthTenantsSdlCommandIds.s_removeConnection
		sdlObjectComp: Component {
			RemoveConnectionPayload {
				onFinished: {
					if (m_errorMessage && m_errorMessage !== "") {
						root.requestFailed(m_errorMessage)
					} else {
						root.connectionRemoved(root.__removeConnectionInput.m_connectionId || "")
					}
				}
			}
		}
	}

	function removeConnection(connectionId, tenantId) {
		root.__removeConnectionInput.m_connectionId = connectionId || ""
		root.__removeConnectionInput.m_tenantId = tenantId || root.tenantId || ""
		root.__removeConnectionSender.send(root.__removeConnectionInput)
	}

	// =========================================================================
	// Cross-tenant messages (phase 2)
	// =========================================================================

	property ListModel crossTenantMessagesModel: ListModel {}

	property SendCrossTenantMessageInput __sendMessageInput: SendCrossTenantMessageInput {}
	property GqlSdlRequestSender __sendMessageSender: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		requestType: 1
		gqlCommandId: ImtauthTenantsSdlCommandIds.s_sendCrossTenantMessage

		sdlObjectComp: Component {
			SendCrossTenantMessagePayload {
				onFinished: {
					if (m_errorMessage && m_errorMessage !== "") {
						PopupManager.addErrorMessage(m_errorMessage, true)
						root.requestFailed(m_errorMessage)
					} else {
						root.crossTenantMessageSent(m_messageId || "")
					}
				}
			}
		}
	}

	property UpdateCrossTenantMessageStatusInput __updateMessageStatusInput: UpdateCrossTenantMessageStatusInput {}
	property string __pendingUpdateMessageId: ""
	property GqlSdlRequestSender __updateMessageStatusSender: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		requestType: 1
		gqlCommandId: ImtauthTenantsSdlCommandIds.s_updateCrossTenantMessageStatus

		sdlObjectComp: Component {
			UpdateCrossTenantMessageStatusPayload {
				onFinished: {
					if (m_errorMessage && m_errorMessage !== "") {
						PopupManager.addErrorMessage(m_errorMessage, true)
						root.requestFailed(m_errorMessage)
					} else {
						root.crossTenantMessageStatusUpdated(root.__pendingUpdateMessageId)
					}
				}
			}
		}
	}

	property GetCrossTenantMessagesInput __getMessagesInput: GetCrossTenantMessagesInput {
		m_direction: "Incoming"
	}
	property GqlSdlRequestSender __getMessagesSender: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		gqlCommandId: ImtauthTenantsSdlCommandIds.s_getCrossTenantMessages

		sdlObjectComp: Component {
			GetCrossTenantMessagesPayload {
				onFinished: {
					if (m_errorMessage && m_errorMessage !== "") {
						PopupManager.addErrorMessage(m_errorMessage, true)
						root.requestFailed(m_errorMessage)
					} else {
						root.__populateCrossTenantMessagesModel(m_messages)
					}
				}
			}
		}
	}

	function __populateCrossTenantMessagesModel(messages) {
		root.crossTenantMessagesModel.clear()
		if (messages) {
			for (var i = 0; i < messages.count; ++i) {
				var msg = messages.get(i).item
				if (!msg)
					continue
				root.crossTenantMessagesModel.append({
					"id": msg.m_id || "",
					"messageId": msg.m_id || "",
					"sourceTenantId": msg.m_sourceTenantId || "",
					"targetTenantId": msg.m_targetTenantId || "",
					"contractId": msg.m_contractId || "",
					"linkId": msg.m_linkId || "",
					"sourceObjectId": msg.m_sourceObjectId || "",
					"targetObjectId": msg.m_targetObjectId || "",
					"messageType": msg.m_messageType || CrossTenantMessageTypeEnum.s_custom,
					"customType": msg.m_customType || "",
					"payload": msg.m_payload || "",
					"status": msg.m_status || CrossTenantMessageStatusEnum.s_created,
					"errorMessage": msg.m_errorMessage || "",
					"createdAt": msg.m_createdAt || "",
					"updatedAt": msg.m_updatedAt || "",
					"expiresAt": msg.m_expiresAt || ""
				})
			}
		}
		root.crossTenantMessagesReceived(messages || [])
	}

	function fetchCrossTenantMessages(tenantId, direction) {
		root.__getMessagesInput.m_tenantId = tenantId || root.tenantId || ""
		if (direction && direction !== "")
			root.__getMessagesInput.m_direction = direction
		root.__getMessagesSender.send(root.__getMessagesInput)
	}

	// The link of the two organizations in the contract authorizes the message
	function sendCrossTenantMessage(sourceTenantId, targetTenantId, contractId, linkId, messageType, payload, sourceObjectId, customType, expiresAt) {
		root.__sendMessageInput.m_sourceTenantId = sourceTenantId || root.tenantId || ""
		root.__sendMessageInput.m_targetTenantId = targetTenantId || ""
		root.__sendMessageInput.m_contractId = contractId || ""
		root.__sendMessageInput.m_linkId = linkId || ""
		root.__sendMessageInput.m_messageType = messageType || CrossTenantMessageTypeEnum.s_custom
		root.__sendMessageInput.m_payload = payload || ""
		root.__sendMessageInput.m_sourceObjectId = sourceObjectId || ""
		root.__sendMessageInput.m_customType = customType || ""
		root.__sendMessageInput.m_expiresAt = expiresAt || ""
		root.__sendMessageSender.send(root.__sendMessageInput)
	}

	function updateCrossTenantMessageStatus(messageId, status, errorMessage) {
		root.__pendingUpdateMessageId = messageId || ""
		root.__updateMessageStatusInput.m_messageId = messageId || ""
		root.__updateMessageStatusInput.m_status = status || CrossTenantMessageStatusEnum.s_created
		root.__updateMessageStatusInput.m_errorMessage = errorMessage || ""
		root.__updateMessageStatusSender.send(root.__updateMessageStatusInput)
	}

	// =========================================================================
	// Order requests (phase 3)
	// =========================================================================

	property ListModel orderRequestsModel: ListModel {}

	property ConfirmOrderRequestInput __confirmOrderRequestInput: ConfirmOrderRequestInput {}
	property string __pendingConfirmOrderRequestId: ""
	property GqlSdlRequestSender __confirmOrderRequestSender: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		requestType: 1
		gqlCommandId: ImtauthTenantsSdlCommandIds.s_confirmOrderRequest

		sdlObjectComp: Component {
			ConfirmOrderRequestPayload {
				onFinished: {
					if (m_errorMessage && m_errorMessage !== "") {
						PopupManager.addErrorMessage(m_errorMessage, true)
						root.requestFailed(m_errorMessage)
					} else {
						root.orderRequestConfirmed(root.__pendingConfirmOrderRequestId)
					}
				}
			}
		}
	}

	property RejectOrderRequestInput __rejectOrderRequestInput: RejectOrderRequestInput {}
	property string __pendingRejectOrderRequestId: ""
	property GqlSdlRequestSender __rejectOrderRequestSender: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		requestType: 1
		gqlCommandId: ImtauthTenantsSdlCommandIds.s_rejectOrderRequest

		sdlObjectComp: Component {
			RejectOrderRequestPayload {
				onFinished: {
					if (m_errorMessage && m_errorMessage !== "") {
						PopupManager.addErrorMessage(m_errorMessage, true)
						root.requestFailed(m_errorMessage)
					} else {
						root.orderRequestRejected(root.__pendingRejectOrderRequestId)
					}
				}
			}
		}
	}

	property UpdateOrderRequestStatusInput __updateOrderRequestStatusInput: UpdateOrderRequestStatusInput {}
	property string __pendingUpdateOrderRequestId: ""
	property GqlSdlRequestSender __updateOrderRequestStatusSender: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		requestType: 1
		gqlCommandId: ImtauthTenantsSdlCommandIds.s_updateOrderRequestStatus

		sdlObjectComp: Component {
			UpdateOrderRequestStatusPayload {
				onFinished: {
					if (m_errorMessage && m_errorMessage !== "") {
						PopupManager.addErrorMessage(m_errorMessage, true)
						root.requestFailed(m_errorMessage)
					} else {
						root.orderRequestStatusUpdated(root.__pendingUpdateOrderRequestId)
					}
				}
			}
		}
	}

	property GetOrderRequestsInput __getOrderRequestsInput: GetOrderRequestsInput {}
	property GqlSdlRequestSender __getOrderRequestsSender: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		gqlCommandId: ImtauthTenantsSdlCommandIds.s_getOrderRequests

		sdlObjectComp: Component {
			GetOrderRequestsPayload {
				onFinished: {
					if (m_errorMessage && m_errorMessage !== "") {
						PopupManager.addErrorMessage(m_errorMessage, true)
						root.requestFailed(m_errorMessage)
					} else {
						root.__populateOrderRequestsModel(m_orderRequests)
					}
				}
			}
		}
	}

	function __populateOrderRequestsModel(orderRequests) {
		root.orderRequestsModel.clear()
		if (orderRequests) {
			for (var i = 0; i < orderRequests.count; ++i) {
				var ord = orderRequests.get(i).item
				if (!ord)
					continue
				root.orderRequestsModel.append({
					"orderRequestId": ord.m_id || "",
					"messageId": ord.m_messageId || "",
					"sourceTenantId": ord.m_sourceTenantId || "",
					"targetTenantId": ord.m_targetTenantId || "",
					"contractId": ord.m_contractId || "",
					"linkId": ord.m_linkId || "",
					"sourceOrderId": ord.m_sourceOrderId || "",
					"articleNumber": ord.m_articleNumber || "",
					"quantity": ord.m_quantity || 0,
					"note": ord.m_note || "",
					"status": ord.m_status || OrderRequestStatusEnum.s_received,
					"statusNote": ord.m_statusNote || "",
					"createdAt": ord.m_createdAt || "",
					"updatedAt": ord.m_updatedAt || ""
				})
			}
		}
		root.orderRequestsReceived(orderRequests || [])
	}

	function fetchOrderRequests(tenantId) {
		root.__getOrderRequestsInput.m_tenantId = tenantId || root.tenantId || ""
		root.__getOrderRequestsSender.send(root.__getOrderRequestsInput)
	}

	function confirmOrderRequest(orderRequestId, note) {
		root.__pendingConfirmOrderRequestId = orderRequestId || ""
		root.__confirmOrderRequestInput.m_orderRequestId = orderRequestId || ""
		root.__confirmOrderRequestInput.m_note = note || ""
		root.__confirmOrderRequestSender.send(root.__confirmOrderRequestInput)
	}

	function rejectOrderRequest(orderRequestId, reason) {
		root.__pendingRejectOrderRequestId = orderRequestId || ""
		root.__rejectOrderRequestInput.m_orderRequestId = orderRequestId || ""
		root.__rejectOrderRequestInput.m_reason = reason || ""
		root.__rejectOrderRequestSender.send(root.__rejectOrderRequestInput)
	}

	function updateOrderRequestStatus(orderRequestId, status, note) {
		root.__pendingUpdateOrderRequestId = orderRequestId || ""
		root.__updateOrderRequestStatusInput.m_orderRequestId = orderRequestId || ""
		root.__updateOrderRequestStatusInput.m_status = status || OrderRequestStatusEnum.s_received
		root.__updateOrderRequestStatusInput.m_note = note || ""
		root.__updateOrderRequestStatusSender.send(root.__updateOrderRequestStatusInput)
	}

	// =========================================================================
	// List data providers (Roles / Groups / invitable Users / Tenants)
	// The changes of a list are followed once it is read: a user who may not see the list (the creator of an organization
	// in the personal space) asks for no subscription the server refuses, and an unread list needs no refresh
	// =========================================================================

	property FilterableSelectGqlDataProvider roleListDataProvider: FilterableSelectGqlDataProvider {
		collectionId: "Roles"
		followsCollectionChanges: true
		pageSize: 50
	}

	property RemoteCollectionChangeListener __rolesCollectionChangeListener: RemoteCollectionChangeListener {
		collectionId: root.roleListDataProvider.hasRequested ? "Roles" : ""
		currentUserId: AuthorizationController.getUserId()

		function getHeaders() {
			if (root.roleListDataProvider && root.roleListDataProvider.getHeaders)
				return root.roleListDataProvider.getHeaders()
			return {}
		}

		onChanged: {
			if (changeInfo && changeInfo.valid)
				root.__refreshDataProvider(root.roleListDataProvider)
		}
	}

	property FilterableSelectGqlDataProvider groupListDataProvider: FilterableSelectGqlDataProvider {
		collectionId: "Groups"
		followsCollectionChanges: true
		pageSize: 50
	}

	property RemoteCollectionChangeListener __groupsCollectionChangeListener: RemoteCollectionChangeListener {
		collectionId: root.groupListDataProvider.hasRequested ? "Groups" : ""
		currentUserId: AuthorizationController.getUserId()

		function getHeaders() {
			if (root.groupListDataProvider && root.groupListDataProvider.getHeaders)
				return root.groupListDataProvider.getHeaders()
			return {}
		}

		onChanged: {
			if (changeInfo && changeInfo.valid)
				root.__refreshDataProvider(root.groupListDataProvider)
		}
	}

	// The groups of the organization, several chosen at once
	property FilterableSelectGqlDataProvider groupsMultiSelectDataProvider: FilterableSelectGqlDataProvider {
		collectionId: "Groups"
		followsCollectionChanges: true
		pageSize: 50
		multiSelect: true
		excludeSelected: false
	}

	property FilterableSelectGqlDataProvider invitableUsersListDataProvider: FilterableSelectGqlDataProvider {
		collectionId: "UsersForInvitation"
		multiSelect: true
	}

	property RemoteCollectionChangeListener __invitableUsersCollectionChangeListener: RemoteCollectionChangeListener {
		collectionId: root.invitableUsersListDataProvider.hasRequested ? "UsersForInvitation" : ""
		currentUserId: AuthorizationController.getUserId()

		function getHeaders() {
			if (root.invitableUsersListDataProvider && root.invitableUsersListDataProvider.getHeaders)
				return root.invitableUsersListDataProvider.getHeaders()
			return {}
		}

		onChanged: {
			if (changeInfo && changeInfo.valid)
				root.__refreshDataProvider(root.invitableUsersListDataProvider)
		}
	}

	// =========================================================================
	// Audit log
	// =========================================================================

	property GetAuditMessagesInput __getAuditMessagesInput: GetAuditMessagesInput {}
	// logType -> the number of the last request of the log type. One sender a request, and only the answer of the last
	// request of a log type reaches the pages: an older answer of the same page, which may come later, is dropped, and
	// the answer of one log type never reaches the page of another
	property var __lastAuditRequestNumbers: ({})
	property int __auditRequestNumber: 0
	property Component __auditMessagesRequestComp: Component {
		GqlSdlRequestSender {
			id: auditSender
			permissionPath: root.permissionPath
			gqlCommandId: ImtauthTenantsSdlCommandIds.s_getAuditMessages

			property string logType: ""
			property int requestNumber: 0
			property bool isCompleted: false

			// Once a request: the answer, a failure of the server or of the transport
			function complete(messages, totalCount, errorText) {
				if (auditSender.isCompleted)
					return
				auditSender.isCompleted = true
				var completedLogType = auditSender.logType
				var isLatest = root.__lastAuditRequestNumbers[completedLogType] === auditSender.requestNumber
				auditSender.destroy()
				if (!isLatest)
					return
				if (errorText !== "") {
					root.auditMessagesFailed(completedLogType, errorText)
					root.requestFailed(errorText)
				}
				else {
					root.auditMessagesReceived(completedLogType, messages, totalCount)
				}
			}

			// A transport error (server unreachable, 5xx, no data) creates no payload: the page must learn it too
			function onError(message, type) {
				auditSender.complete([], 0, message || qsTr("The audit log could not be read"))
			}

			onFinished: {
				if (status < 0)
					auditSender.complete([], 0, qsTr("The audit log could not be read"))
			}

			sdlObjectComp: Component {
				GetAuditMessagesPayload {
					onFinished: {
						if (m_errorMessage && m_errorMessage !== "")
							auditSender.complete([], 0, m_errorMessage)
						else
							auditSender.complete(root.__auditMessageRows(m_messages), m_totalCount || 0, "")
					}
				}
			}
		}
	}

	function __auditMessageRows(messages) {
		var rows = []
		if (!messages)
			return rows
		for (var i = 0; i < messages.count; ++i) {
			var message = messages.get(i).item
			if (!message)
				continue
			rows.push({
				"id": message.m_id || String(i),
				"logType": message.m_logType || "",
				"category": message.m_category || 0,
				"eventId": message.m_eventId || "",
				"text": message.m_text || "",
				"source": message.m_source || "",
				"actorId": message.m_actorId || "",
				"actorName": message.m_actorName || "",
				"subjectId": message.m_subjectId || "",
				"subjectName": message.m_subjectName || "",
				"productId": message.m_productId || "",
				"isFailure": message.m_isFailure === true,
				"time": message.m_time || ""
			})
		}
		return rows
	}

	function fetchAuditMessages(tenantId, logType, minCategory, text, period, offset, count) {
		var requestLogType = logType || ""
		var requestNumber = ++root.__auditRequestNumber
		root.__lastAuditRequestNumbers[requestLogType] = requestNumber
		var sender = root.__auditMessagesRequestComp.createObject(root, {"logType": requestLogType, "requestNumber": requestNumber})
		if (!sender) {
			root.auditMessagesFailed(requestLogType, qsTr("The audit log could not be read"))
			return
		}
		root.__getAuditMessagesInput.m_tenantId = tenantId || root.tenantId || ""
		root.__getAuditMessagesInput.m_logType = requestLogType
		root.__getAuditMessagesInput.m_minCategory = minCategory || 0
		root.__getAuditMessagesInput.m_text = text || ""
		root.__getAuditMessagesInput.m_period = period || ""
		root.__getAuditMessagesInput.m_offset = offset || 0
		root.__getAuditMessagesInput.m_count = count || 50
		sender.send(root.__getAuditMessagesInput)
	}

	property FilterableSelectGqlDataProvider tenantsListDataProvider: FilterableSelectGqlDataProvider {
		collectionId: "Tenants"
		pageSize: 50
	}

	property FilterableSelectGqlDataProvider connectionsDataProvider: FilterableSelectGqlDataProvider{
		collectionId: "TenantConnections"
		multiSelect: false
	}
}
