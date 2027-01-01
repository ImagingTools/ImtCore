pragma Singleton

import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0
import imtgui 1.0
import imtguigql 1.0
import imtauthgui 1.0
import imtauthUsersSdl 1.0
import imtauthAuthorizationSdl 1.0
import imtauthSessionsSdl 1.0
import imtauthTenantsSdl 1.0
import imtauthTenantMembershipsSdl 1.0
import Qt.labs.settings 1.0

QtObject {
	id: root;
	
	property string permissionPath: ""
	property string productId: "";
	// The product whose data a console administers now; requests go in its context while it is set.
	property string administeredProductId: "";
	
	signal userModeChanged(string userMode);
	signal superuserExistResult(string status, string error);
	signal loginFailed(string message);
	// The credentials are right, but the password has expired and must be changed before the login
	signal passwordChangeRequired();
	// The password was right; the sign-in waits for the code of the second factor (mfaCode)
	signal mfaRequired();
	// The password was right; a second factor must be set up first (MfaApiClient)
	signal mfaSetupRequired();
	
	signal loggedIn();
	signal loggedOut();
	signal tenantSelected(string tenantId);
	signal tenantSelectionFailed(string error);
	// Allows document views that do not register a global service to veto an implicit switch.
	signal checkImplicitTenantSwitch(var request);

	function canSwitchTenantImplicitly(hasUnsavedDocuments){
		var request = {"blocked": hasUnsavedDocuments === true}
		root.checkImplicitTenantSwitch(request)
		return !request.blocked
	}
	signal changePasswordSuccessfully();
	signal changePasswordFailed(string message, var violatedRules);
	signal registerSuccessfully();
	signal registerFailed(string message, var violatedRules);
	// The account is created after the code sent to its e-mail is confirmed
	signal registrationConfirmationRequired(string registrationId);
	signal registrationConfirmationFailed(string message);

	// --- Sign-in with external accounts (Google, Apple, Facebook) ---
	signal externalLoginProvidersLoaded();
	// The system use notification (IEC 62443-4-2 CR 1.12) was read from the server
	signal systemUseNotificationLoaded();
	signal externalAccountLinked(string providerId);
	signal externalLoginFailed(string message);
	// The external account is known; the sign-in waits for the code of the second factor (completeExternalLoginWithCode)
	signal externalLoginMfaRequired(string message);
	// The organization of the user signs in with this provider only
	signal externalProviderRequired(string providerId, string providerName);

	// --- Tenant membership lifecycle events ---
	// Emitted by membership-aware views (e.g. the user panel) so other
	// components anywhere in the app (e.g. an open TenantEditor) can react and
	// reload without being directly coupled to the originating view.
	signal tenantInvitationReceived(string tenantId, string tenantName, string role);
	signal tenantInvitationAccepted(string tenantId, string membershipId);
	signal tenantInvitationRejected(string tenantId, string membershipId);
	signal tenantOwnershipTransferred(string tenantId);
	signal tenantMembershipRoleChanged(string tenantId, string userId, string role);
	signal tenantMembershipRemoved(string tenantId, string userId);
	signal tenantInvitationRevoked(string tenantId, string invitationId);
	// The members or invitations of the organization of the session changed, whoever changed them
	signal tenantMembersChanged(string tenantId);
	// The organization of the session has a new name, whoever changed it
	signal tenantRenamed(string tenantId, string tenantName);
	// Membership notifications were lost while the connection was down; membership views re-read their data.
	signal membershipNotificationsResumed();
	// The organizations the user may switch to changed: what shows them reads them again
	signal organizationsChanged();
	// The permissions of the session changed (granted or taken) and are read again: what shows them is rebuilt
	signal accessChanged();
	// The rights of the user to manage the organization changed: they belong to the membership, not to the session
	signal organizationAccessChanged();

	// Properties to store remember me state and credentials
	property bool rememberMe: false
	// System use notification shown before the sign-in; empty: none
	property string systemUseNotificationText: ""
	property bool systemUseNotificationAcknowledgmentRequired: false
	// Set by the sign-in page when the user accepts the notification; sent with every sign-in
	property bool systemUseNotificationAccepted: false
	// The notification is being read: the sign-in waits for it, so it is not refused for a notification not shown yet
	property bool systemUseNotificationLoading: false
	property string lastUser: ""
	property string storedRefreshToken: ""
	property bool __loginSettingsLoading: false
	property string currentTenantId: ""
	property string currentTenantName: ""
	property var __permissionsRefreshCallbacks: []
	// The organization of the session was closed: its token is refused until the session goes on without it
	property bool __tenantRemovalSwitchInProgress: false
	// The refresh asked to leave the closed organization is under way: answered still in it, the server cannot continue without it
	property bool __removalRefreshSent: false
	// The refresh asks whether the refused organization is closed: a refusal came, no notification told it
	property bool __organizationRefused: false
	// A kept session is being restored: the application opens when its permissions are known
	property bool __restorePending: false
	// The organization the user leaves, removes or deactivates now (setOrganizationClosedByUser)
	property string organizationClosedByUser: ""
	property string __closedByUserMessage: ""
	property bool __tenantSwitchInProgress: false
	readonly property bool tenantSwitchInProgress: root.__tenantSwitchInProgress
	property string __pendingTenantId: ""
	property bool __hasPendingTenantSwitch: false
	// An inactive organization cannot be selected; it is activated outside of any organization first.
	property string __activationTenantId: ""
	// Asks after an interactive sign-in which organization to enter: chooseOrganization(userId), answered by enterOrganization
	property var organizationChooser: null
	// The organization chosen at sign-in is being entered: the application is shown once it is
	property bool __loginOrganizationPending: false

	property bool __refreshInProgress: false
	property int __sessionGeneration: 0
	property bool __switchAwaitingPermissions: false
	property bool __permissionsInFlight: false
	property bool __permissionsRetried: false
	property bool __browserSessionStored: false
	// The tabs of a browser share one stored session: a tab follows the session another tab of the same user stored
	property bool followsBrowserSession: Qt.platform.os === "web"
	// How often a refused refresh looks for the token another tab may be storing, before it ends the session
	property int __refusedRefreshChecks: 0
	// Another tab replaced the session while this one has unsaved work: it is followed once the work is closed
	property bool __followDeferred: false
	readonly property string __followDeferredMessageId: "SessionReplacedInAnotherTab"
	readonly property string __organizationClosedMessageId: "OrganizationClosed"
	readonly property string __sessionEndedMessageId: "SessionEnded"
	property var __pendingRetryQueue: []
	// Part of the lifetime of an access token after which it is refreshed ahead
	property real refreshAheadRatio: 0.8
	// A refresh the server could not answer is asked again after this pause (ms); the session is kept meanwhile
	property int refreshRetryInterval: 5000
	// A request refused again this soon (ms) after it was sent again with a new token is not refreshed and sent again once more
	property int repeatedRefusalWindow: 30000
	property var __recentRetries: []
	// What the server answered about the superuser before a remembered session was restored
	property string __restoreStatus: ""
	property string __restoreError: ""
	// The token of the session a logout closes at the server
	property string __logoutToken: ""
	property bool __authFailedDuringSwitch: false
	// When a refusal of a subscription asked for a refresh last
	property real __subscriptionRefreshAt: 0

	// Sign-in with external accounts: set per application in ACC (ExternalLoginEnabled), delivered with GetApplicationInfo.
	readonly property bool externalLoginEnabled: ApplicationInfoProvider.externalLoginEnabled
	// Providers offered by the server: [{ "id", "name", "type" }]
	property var externalLoginProviders: []
	property bool externalLoginInProgress: false
	property string externalLoginProviderId: ""
	property string __externalLoginId: ""
	property bool __externalLoginIsLink: false
	property real __externalLoginDeadline: 0
	// Prepared logins: [{ "providerId", "isLink", "loginId", "authorizationUrl", "preparedAt" }]
	property var __preparedLogins: []
	property var __prepareQueue: []
	// The server shows its sign-in page in the language the login was prepared with
	property string interfaceLanguage: context ? context.language : ""
	onInterfaceLanguageChanged: root.__renewPreparedLogins()
	property var __preparingProvider: null
	readonly property string authenticationTokenHeaderId: "x-authentication-token"

	// Set per application in ACC and delivered with GetApplicationInfo; without tenants
	// no tenant or organization request is sent at all.
	readonly property bool tenantsEnabled: ApplicationInfoProvider.tenantsEnabled

	// Whether the organizations of the installation have connection codes: without them the pages do not offer to connect by a code
	property bool connectionCodesEnabled: true

	property GqlSdlRequestSender __connectionCodeSettingsRequest: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		gqlCommandId: ImtauthTenantsSdlCommandIds.s_getConnectionCodeSettings

		sdlObjectComp: Component {
			GetConnectionCodeSettingsPayload {
				onFinished: {
					root.connectionCodesEnabled = m_enabled
				}
			}
		}

		function onError(message, type) {
			// Older servers do not know the setting, and their organizations have the codes
		}
	}

	// --- Pending invitations tracking ---
	property int pendingInvitationsCount: 0
	property var pendingInvitations: []

	function refreshPendingInvitations() {
		if (!root.tenantsEnabled)
			return
		if (!root.userTokenProvider.accessToken || root.userTokenProvider.accessToken === "")
			return
		root.__sendBound(root.__pendingInvitationsRequest, root.__pendingInvitationsInput)
	}

	function __startTenantTracking() {
		if (!root.tenantsEnabled)
			return
		root.refreshPendingInvitations()
		root.__sendBound(root.__connectionCodeSettingsRequest)
		__membershipSubscription.registerSubscription()
		__organizationMembersSubscription.registerSubscription()
	}

	function __stopTenantTracking() {
		__membershipSubscription.unRegisterSubscription()
		__organizationMembersSubscription.unRegisterSubscription()
	}

	function __updatePendingInvitations(invitationsList) {
		var list = []
		if (invitationsList) {
			for (var i = 0; i < invitationsList.count; i++) {
				var inv = invitationsList.get(i).item
				if (inv) {
					list.push({
						"id": inv.m_id || "",
						"tenantId": inv.m_tenantId || "",
						"tenantName": inv.m_tenantName || "",
						"role": inv.m_role || "",
						"invitedByUserId": inv.m_invitedByUserId || "",
						"createdAt": inv.m_createdAt || ""
					})
				}
			}
		}
		root.pendingInvitations = list
		root.pendingInvitationsCount = list.length
	}

	property GetMyTenantInvitationsInput __pendingInvitationsInput: GetMyTenantInvitationsInput {
		m_statuses: ["Pending"]
	}

	property GqlSdlRequestSender __pendingInvitationsRequest: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		gqlCommandId: ImtauthTenantMembershipsSdlCommandIds.s_getMyTenantInvitations

		sdlObjectComp: Component {
			GetMyTenantInvitationsPayload {
				onFinished: {
					root.__updatePendingInvitations(m_invitations)
				}
			}
		}

		function onError(message, type) {
			// Silently ignore errors for invitation polling
		}
	}

	property Settings storage: Settings {
		category: "AuthorizationController"
	}
	
	// Load settings from LocalStorage on component creation
	Component.onCompleted: {
		loadLoginSettings();
		Events.subscribeEvent("AccessTokenUnauthorized", root.onAccessTokenUnauthorizedEvent);
		Events.subscribeEvent("AccessTokenForbidden", root.onAccessTokenForbiddenEvent);
	}

	Component.onDestruction: {
		Events.unSubscribeEvent("AccessTokenUnauthorized", root.onAccessTokenUnauthorizedEvent);
		Events.unSubscribeEvent("AccessTokenForbidden", root.onAccessTokenForbiddenEvent);
	}
	
	// Watch for changes and save to LocalStorage
	onRememberMeChanged: {
		if (!root.__loginSettingsLoading)
			storage.setValue("Login_rememberMe", root.rememberMe ? "true" : "false")
	}
	onLastUserChanged: saveLoginSettings()
	onStoredRefreshTokenChanged: saveLoginSettings()

	// Refresh pending invitations on relevant events (including when sender revokes)
	onExternalLoginEnabledChanged: {
		root.loadExternalLoginProviders()
	}

	onLoggedIn: {
		PopupManager.closeMessage(root.__sessionEndedMessageId)
		root.__clearPreparedLogins()
		root.__startTenantTracking()
		root.__accessSubscription.registerSubscription()
	}
	onLoggedOut: {
		root.__clearPreparedLogins()
		root.__stopTenantTracking()
		root.__accessSubscription.unRegisterSubscription()
		__subscriptionRefreshAt = 0
	}

	property Timer __refreshAheadTimer: Timer {
		repeat: false
		onTriggered: {
			root.__refreshAhead()
		}
	}

	// Another tab switched the organization, rotated the tokens or signed out: applied here without waiting for a request
	property Timer __browserSessionTimer: Timer {
		interval: 2000
		repeat: true
		running: root.followsBrowserSession
		onTriggered: {
			root.__checkBrowserSession()
		}
	}

	property Timer __refusedRefreshTimer: Timer {
		interval: 1000
		onTriggered: {
			root.completeTokenRefresh(false)
		}
	}

	property Connections __accessTokenConnections: Connections {
		target: root.userTokenProvider

		function onAccessTokenChanged() {
			root.__scheduleRefreshAhead(root.userTokenProvider.accessToken)
		}
	}

	property Timer __refreshRetryTimer: Timer {
		interval: root.refreshRetryInterval
		onTriggered: {
			if (!root.__refreshInProgress && root.userTokenProvider.refreshToken)
				root.__startRefresh()
		}
	}
	// The application info can arrive after a restored session has already logged in.
	onTenantsEnabledChanged: {
		if (!root.userTokenProvider.accessToken || root.userTokenProvider.accessToken === "")
			return
		if (root.tenantsEnabled)
			root.__startTenantTracking()
		else
			root.__stopTenantTracking()
	}
	onTenantInvitationReceived: refreshPendingInvitations()
	onTenantInvitationAccepted: refreshPendingInvitations()
	onTenantInvitationRejected: refreshPendingInvitations()
	onTenantInvitationRevoked: refreshPendingInvitations()

	// --- Subscription client for membership notifications ---
	property SubscriptionClient __membershipSubscription: SubscriptionClient {
		gqlCommandId: "OnMembershipNotification"
		autoSubscribe: false

		function getHeaders() { return {} }

		onMessageReceived: {
			if (!data) return
			var notificationType = data.containsKey("notificationType") ? data.getData("notificationType") : ""
			var membershipId = data.containsKey("membershipId") ? data.getData("membershipId") : ""
			var userId = data.containsKey("userId") ? data.getData("userId") : ""
			var tenantId = data.containsKey("tenantId") ? data.getData("tenantId") : ""
			var tenantName = data.containsKey("tenantName") ? data.getData("tenantName") : ""
			var role = data.containsKey("role") ? data.getData("role") : ""
			// The notification center keeps the message for the user; here only the state of the views follows
			if (notificationType === "InvitationReceived" || notificationType === 0) {
				root.tenantInvitationReceived(tenantId, tenantName, role)
			} else if (notificationType === "InvitationAccepted" || notificationType === 1) {
				root.tenantInvitationAccepted(tenantId, membershipId)
			} else if (notificationType === "InvitationRejected" || notificationType === 2) {
				root.tenantInvitationRejected(tenantId, membershipId)
			} else if (notificationType === "OwnershipTransferred" || notificationType === 3) {
				root.tenantOwnershipTransferred(tenantId)
				if (tenantId !== "" && tenantId === root.currentTenantId){
					root.__onAccessChanged(true)
				}
			} else if (notificationType === "MembershipRoleChanged" || notificationType === 4) {
				root.tenantMembershipRoleChanged(tenantId, userId, role)
			} else if (notificationType === "MembershipRemoved" || notificationType === 5) {
				root.tenantMembershipRemoved(tenantId, userId)
				root.__leaveRemovedTenant(tenantId, userId)
			} else if (notificationType === "InvitationRevoked" || notificationType === 6) {
				root.tenantInvitationRevoked(tenantId, membershipId)
			}
		}

		onRefreshRequired: {
			root.refreshPendingInvitations()
			root.membershipNotificationsResumed()
		}
	}

	// The server tells a change of the access of the session: the permissions apply at once, not with the next refresh
	property SubscriptionClient __accessSubscription: SubscriptionClient {
		gqlCommandId: "OnAccessChanged"
		autoSubscribe: false

		function getHeaders() { return {} }

		onMessageReceived: {
			root.__onAccessChanged(true)
		}

		// Changes may have been missed while the connection was down: told only when the permissions differ
		onRefreshRequired: {
			root.__onAccessChanged(false)
		}
	}

	function __onAccessChanged(isChangeTold) {
		if (!root.isLoggedIn())
			return

		let permissionsBefore = root.normalizePermissions(root.userTokenProvider.permissions).join(";")
		root.refreshPermissions(function(){
			let permissionsAfter = root.normalizePermissions(root.userTokenProvider.permissions).join(";")
			if (isChangeTold || permissionsAfter !== permissionsBefore) {
				root.accessChanged()
			}
		})
	}

	// The members of the organization of the session; the server sends it to everybody working inside it
	property SubscriptionClient __organizationMembersSubscription: SubscriptionClient {
		gqlCommandId: "OnOrganizationMembersChanged"
		autoSubscribe: false

		function getHeaders() { return {} }

		onMessageReceived: {
			if (!data || !data.containsKey("tenantId"))
				return
			let tenantId = data.getData("tenantId")
			let newName = data.containsKey("tenantName") ? data.getData("tenantName") : ""
			if (!newName){
				root.tenantMembersChanged(tenantId)
				return
			}
			if (tenantId === root.currentTenantId)
				root.updateCurrentTenantName(newName)
			root.tenantRenamed(tenantId, newName)
		}

		onRefreshRequired: {
			root.tenantMembersChanged(root.currentTenantId)
		}
	}

	onProductIdChanged: {
		if (Qt.platform.os !== "web" && productId !== ""){
			userTokenProvider.authorizationGqlModel.SetProductId(productId)
		}
	}
	
	function loadLoginSettings() {
		// The change handlers save the login settings: while they are read, nothing is saved, otherwise the values that are not read yet are
		// written over the stored ones
		root.__loginSettingsLoading = true;
		let rememberMeStr = storage.value("Login_rememberMe", "");
		root.rememberMe = (rememberMeStr === "true");
		root.lastUser = storage.value("Login_lastUser", "");
		root.storedRefreshToken = storage.value("Login_storedRefreshToken", "");
		root.__loginSettingsLoading = false;
	}

	function normalizePermissions(rawPermissions) {
		if (rawPermissions === undefined || rawPermissions === null)
			return [];

		if (Array.isArray(rawPermissions))
			return rawPermissions;

		if (typeof rawPermissions === "string") {
			let value = rawPermissions.trim();
			if (value === "")
				return [];

			if (value.indexOf(";") >= 0)
				return value.split(";").filter(function(item){ return item !== ""; });

			if (value.indexOf(",") >= 0)
				return value.split(",").filter(function(item){ return item !== ""; });

			return [value];
		}

		return [];
	}

	function refreshPermissions(callback) {
		if (!root.userTokenProvider.accessToken || root.userTokenProvider.accessToken === "") {
			root.userTokenProvider.permissions = [];
			if (callback)
				callback(true);
			return;
		}

		if (callback){
			let callbacks = root.__permissionsRefreshCallbacks.slice();
			callbacks.push(callback);
			root.__permissionsRefreshCallbacks = callbacks;
		}

		if (!root.__permissionsInFlight) {
			root.__permissionsInFlight = true
			getPermissionsInput.m_accessToken = root.userTokenProvider.accessToken
			root.__sendBound(getPermissionsGqlSender, getPermissionsInput)
		}
	}

	function __completePermissionsRefresh(){
		root.__permissionsInFlight = false
		root.__permissionsRetried = false
		let generation = root.__sessionGeneration
		let callbacks = root.__permissionsRefreshCallbacks;
		root.__permissionsRefreshCallbacks = [];

		for (let i = 0; i < callbacks.length && generation === root.__sessionGeneration; i++){
			callbacks[i](true);
		}
	}
	
	function saveLoginSettings() {
		if (root.__loginSettingsLoading){
			return;
		}

		storage.setValue("Login_rememberMe", root.rememberMe ? "true" : "false");
		storage.setValue("Login_lastUser", root.lastUser);
		storage.setValue("Login_storedRefreshToken", root.storedRefreshToken);
		let ownToken = root.storedRefreshToken && root.storedRefreshToken === root.userTokenProvider.refreshToken &&
				root.lastUser === root.userTokenProvider.login
		storage.setValue("Login_sessionKey", ownToken ? root.__sessionKey(root.getAccessToken()) : "");
	}
	
	property XmlHttpRequestProxy requestProxy: XmlHttpRequestProxy {
		onForbidden: {
			if (credentialsChanged && !(gqlRequestRef && gqlRequestRef.sessionOwner))
				return
			if (gqlRequestRef && gqlRequestRef.sessionOwner &&
					(gqlRequestRef.detachedLogout || !gqlRequestRef.isCurrent())) {
				return
			}
			let owner = gqlRequestRef ? gqlRequestRef.sessionOwner : null
			// Another tab replaced the session: refused is the one before
			if (root.__followBrowserSession())
				return
			let isRefreshRefused = owner && (owner === root.refreshTokenGqlSender || owner === root.refreshTokenForLoginGqlSender)
			if (!isRefreshRefused && root.__leaveRefusedOrganization())
				return
			console.warn("Auth: HTTP 403 Forbidden — logout")
			root.logoutForce(qsTr("Access denied. Please sign in again."))
		}

		onUnauthorized: {
			if (credentialsChanged && !(gqlRequestRef && gqlRequestRef.sessionOwner)) {
				root.__dropRequest(gqlRequestRef)
				return
			}
			// Access token expired/rejected by server — reactive recovery via refresh token.
			console.warn("Auth: HTTP 401 Unauthorized")
			root.handleAuthFailure(gqlData, gqlRequestRef, gqlHeaders)
		}

		onInternalError: {
			console.warn("Auth: HTTP 500 Internal Error on GraphQL request")
		}
	}

	// WebSocket subscription path reports the same Unauthorized/Forbidden prefixes.
	function onAccessTokenUnauthorizedEvent(parameters) {
		// Refused again soon after the refresh it asked for: the token is not the cause, no refresh in a loop
		if (Date.now() - root.__subscriptionRefreshAt < root.repeatedRefusalWindow) {
			console.warn("Auth: WebSocket auth failure (401) again after a refresh — not refreshed again")
			return
		}

		console.warn("Auth: WebSocket auth failure (401) — attempting refresh")
		root.__subscriptionRefreshAt = Date.now()
		root.handleAuthFailure("", null)
	}

	function onAccessTokenForbiddenEvent(parameters) {
		// The subscriptions register again with the session another tab stored, or that goes on without the closed organization
		if (root.__followBrowserSession())
			return
		if (root.__leaveRefusedOrganization())
			return
		console.warn("Auth: WebSocket auth failure (403) — logout")
		root.logoutForce(qsTr("Access denied. Please sign in again."))
	}

	function isLoggedIn() {
		return root.userTokenProvider.login !== ""
				|| root.userTokenProvider.userId !== ""
				|| root.userTokenProvider.accessToken !== ""
				|| root.userTokenProvider.refreshToken !== ""
	}

	// Headers for RefreshToken: clear auth token header so expired JWT is not sent.
	function __emptyAuthTokenHeaders() {
		var headers = ({})
		headers[root.authenticationTokenHeaderId] = ""
		return headers
	}

	function __sendWithoutAccessToken(sender, input) {
		let generation = root.__sessionGeneration
		let accessToken = root.getAccessToken()
		let model = root.userTokenProvider.authorizationGqlModel
		let savedToken = model.GetGlobalAccessToken()
		model.SetGlobalAccessToken("")
		// JQML v3 has neither throw nor try without catch
		try {
			sender.send(input)
		} catch (error) {
			console.warn("Auth: the request could not be sent:", error)
		}
		if (generation === root.__sessionGeneration && accessToken === root.getAccessToken())
			model.SetGlobalAccessToken(savedToken)
	}

	// A request sent again with a fresh token and refused again: the token is not the cause, it fails
	function __requestId(headers) {
		let names = Object.keys(headers || {})
		for (let i = 0; i < names.length; i++) {
			if (names[i].toLowerCase() === "x-request-id")
				return headers[names[i]]
		}
		return ""
	}

	function __isRepeatedRefusal(gqlData, gqlRequestRef, requestId) {
		let now = Date.now()
		let isRepeated = false
		let retries = []
		for (let i = 0; i < root.__recentRetries.length; i++) {
			let retry = root.__recentRetries[i]
			if (now - retry.time > root.repeatedRefusalWindow) {
				continue
			}
			if (!isRepeated && retry.gqlRequestRef === gqlRequestRef &&
					(requestId || retry.requestId ? requestId === retry.requestId : retry.gqlData === gqlData)) {
				isRepeated = true
				continue
			}
			retries.push(retry)
		}
		root.__recentRetries = retries

		return isRepeated
	}

	// The refused requests that are not sent again end failed
	function __dropPendingRequests() {
		var queue = root.__pendingRetryQueue
		root.__pendingRetryQueue = []
		for (var i = 0; i < queue.length; i++) {
			root.__dropRequest(queue[i].gqlRequestRef)
		}
	}

	function __dropRequest(gqlRequestRef) {
		try {
			if (gqlRequestRef && gqlRequestRef.onAuthorizationLost) {
				gqlRequestRef.onAuthorizationLost()
			}
		} catch (e) {
			console.warn("Auth: a dropped request could not be ended:", e)
		}
	}

	// Each transport owner lives until its own reply; the SDL decoder is shared,
	// but a late reply never dispatches into a new operation on that decoder.
	property Component __boundRequest: Component {
		GqlSdlRequestSender {
			id: request
			property var sessionOwner
			property int generation
			property string userId
			property string tenantId
			property string accessToken
			property string closingRefreshToken
			readonly property bool detachedLogout: request.sessionOwner === root.logoutGqlSender || request.sessionOwner === root.logoutRefreshGqlSender
			gqlCommandId: request.sessionOwner.gqlCommandId
			requestType: request.sessionOwner.requestType
			permissionPath: request.sessionOwner.permissionPath
			inputObjectComp: request.sessionOwner.inputObjectComp

			function isCurrent() {
				return request.detachedLogout || (request.generation === root.__sessionGeneration &&
						request.userId === root.userTokenProvider.userId && request.tenantId === root.currentTenantId &&
						request.accessToken === root.getAccessToken())
			}
			function canDispatch() {
				if (!request.isCurrent())
					return false
				if (request.sessionOwner === root.refreshTokenForLoginGqlSender)
					return root.__checkRestoreSettings()
				return request.detachedLogout || root.__checkSharedSession()
			}
			function getHeaders() { return request.sessionOwner.getHeaders() }
			function onResult(data) {
				if (request.canDispatch()) {
					if (request.sessionOwner === root.logoutGqlSender && data && data.logoutUrl) {
						root.__openProviderLogout(data.logoutUrl)
					}
					else if (request.sessionOwner === root.logoutRefreshGqlSender) {
						if (data && data.ok && data.userSession && data.userSession.accessToken)
							root.__sendLogout(data.userSession.accessToken, "")
					}
					else if (!request.detachedLogout)
						request.sessionOwner.onResult(data)
				}
				request.destroy()
			}
			function onError(message, type) {
				if (!request.detachedLogout && request.canDispatch())
					request.sessionOwner.onError(message, type, request.state)
				request.destroy()
			}
			function onAuthorizationLost() {
				if (request.canDispatch()) {
					if (request.sessionOwner === root.logoutGqlSender && request.closingRefreshToken !== "") {
						root.logoutRefreshGqlSender.refreshToken = request.closingRefreshToken
						root.__sendBound(root.logoutRefreshGqlSender)
					}
					else if (!request.detachedLogout)
						request.sessionOwner.onAuthorizationLost()
				}
				request.destroy()
			}
			onFinished: {
				if (request.state === "Forbidden")
					request.destroy()
			}
		}
	}

	function __sendBound(sender, input, closingRefreshToken) {
		let request = root.__boundRequest.createObject(root, {
			"sessionOwner": sender, "generation": root.__sessionGeneration, "userId": root.userTokenProvider.userId,
			"tenantId": root.currentTenantId, "accessToken": root.getAccessToken(),
			"closingRefreshToken": closingRefreshToken || ""
		})
		if (request.detachedLogout || sender === root.refreshTokenGqlSender || sender === root.refreshTokenForLoginGqlSender)
			root.__sendWithoutAccessToken(request, input)
		else
			request.send(input)
	}

	function handleAuthFailure(gqlData, gqlRequestRef, gqlHeaders) {
		// The requests of the session itself are not refreshed and sent again: each handles its refusal
		let owner = gqlRequestRef ? gqlRequestRef.sessionOwner : null
		if (owner && (gqlRequestRef.detachedLogout || !gqlRequestRef.isCurrent() ||
				owner === root.refreshTokenGqlSender || owner === root.refreshTokenForLoginGqlSender)) {
			root.__dropRequest(gqlRequestRef)
			return
		}

		let requestId = root.__requestId(gqlHeaders)
		if (gqlRequestRef && root.__isRepeatedRefusal(gqlData, gqlRequestRef, requestId)) {
			console.warn("Auth: refused again with the refreshed token — not sent again")
			root.__dropRequest(gqlRequestRef)
			return
		}

		if (owner === root.getPermissionsGqlSender) {
			// Its input also names the access token. Rebuild it after refresh, not from the old body.
			root.__permissionsInFlight = false
			gqlRequestRef.destroy()
			if (root.__permissionsRetried) {
				root.getPermissionsGqlSender.onError("", "")
				return
			}
			root.__permissionsRetried = true
		}
		else if (gqlRequestRef) {
			var queue = root.__pendingRetryQueue.slice()
			queue.push({
				"gqlData": gqlData,
				"gqlRequestRef": gqlRequestRef,
				"generation": root.__sessionGeneration,
				"requestId": requestId,
				"gqlHeaders": gqlHeaders ? gqlHeaders : {}
			})
			root.__pendingRetryQueue = queue
		}

		if (root.__refreshInProgress)
			return

		// Wait for selection. Success drops old work; failure leaves the old tenant current.
		if (root.__tenantSwitchInProgress && !root.__switchAwaitingPermissions && owner !== root.selectTenantGqlSender) {
			root.__authFailedDuringSwitch = true
			return
		}

		if (!root.userTokenProvider.refreshToken || root.userTokenProvider.refreshToken === "") {
			if (!root.isLoggedIn()) {
				root.__dropPendingRequests()
				return
			}

			console.warn("Auth: no refresh token — logout")
			root.logoutForce(qsTr("Your session is no longer valid. Please sign in again."))
			return
		}

		root.__startRefresh()
	}

	function __sessionKey(accessToken) {
		let claims = root.__readTokenClaims(accessToken)
		if (!claims || !claims.sessionId || !claims.userId)
			return ""
		return JSON.stringify([claims.sessionId, claims.userId, claims.tenantId || "", claims.productId || ""])
	}

	// Native Settings needs an explicit sync at credential boundaries to read
	// another application's writes. Ordinary replies use the current view.
	function __syncLoginSettings() {
		if (Qt.platform.os !== "web" && root.storage.sync)
			root.storage.sync()
	}

	// The session the tabs of the browser share, null when it is none of this user. Read from the claims of its token:
	// another tab writes the values one after the other.
	function __storedBrowserSession() {
		if (!root.followsBrowserSession || !root.__browserSessionStored || !root.rememberMe || !root.userTokenProvider.userId)
			return null
		let accessToken = String(root.storage.value("accessToken", ""))
		let claims = root.__readTokenClaims(accessToken)
		let ownClaims = root.__readTokenClaims(root.getAccessToken())
		if (!claims || !ownClaims || !claims.sessionId || claims.userId !== root.userTokenProvider.userId ||
				(claims.productId || "") !== (ownClaims.productId || ""))
			return null
		return {
			"accessToken": accessToken,
			"refreshToken": String(root.storage.value("refreshToken", "")),
			"tenantId": claims.tenantId || "",
			"expiresAt": claims.exp || 0,
			"isOwn": root.__sessionKey(accessToken) === root.__sessionKey(root.getAccessToken())
		}
	}

	// Another tab opened a new session of the same user (it switched the organization, which closes the session before):
	// this tab goes on in it. Unsaved work of the session before is never moved into another one: then the switch waits,
	// unless isForced. Returns false when there is none to follow: only then the session of this tab may end.
	function __followBrowserSession(isForced) {
		let stored = root.__storedBrowserSession()
		if (!stored || stored.isOwn || !stored.refreshToken)
			return false

		if (!isForced && !root.canSwitchTenantImplicitly(false)) {
			root.__deferFollowing()
			return true
		}

		console.log("Auth: another tab replaced the session — followed")
		let isTenantChanged = stored.tenantId !== root.currentTenantId
		let isTold = root.__tenantRemovalSwitchInProgress && !root.__organizationRefused
		let tenantName = root.storage.value("tenantId", "") === stored.tenantId ? String(root.storage.value("tenantName", "")) : ""
		root.__refreshInProgress = false
		root.__refusedRefreshTimer.stop()
		root.__refreshRetryTimer.stop()
		root.__tenantSwitchInProgress = true
		root.__adoptTenantSession({"m_accessToken": stored.accessToken, "m_refreshToken": stored.refreshToken,
				"m_tenantId": stored.tenantId, "m_tenantName": tenantName}, true)
		if (isTenantChanged && !isTold) {
			PopupManager.addInfoMessage(stored.tenantId === "" ? qsTr("You switched to the personal space in another tab.")
					: tenantName !== "" ? qsTr("You switched to \"%1\" in another tab.").arg(tenantName)
					: qsTr("You switched the organization in another tab."), true)
		}
		return true
	}

	// The session of this tab is closed at the server: nothing is asked with it any more, and nothing waits for an answer.
	// __browserSessionTimer follows the other tab as soon as the unsaved work is closed.
	function __deferFollowing() {
		root.__refreshInProgress = false
		root.__refusedRefreshTimer.stop()
		root.__refreshRetryTimer.stop()
		root.__refreshAheadTimer.stop()
		root.__tenantSwitchInProgress = false
		root.__switchAwaitingPermissions = false
		root.__authFailedDuringSwitch = false
		root.__permissionsInFlight = false
		root.__dropPendingRequests()
		if (!root.__followDeferred) {
			root.__followDeferred = true
			PopupManager.addWarningMessage(qsTr("Another tab switched the session. Unsaved changes can no longer be saved here: copy what you need, then close the documents or reload the page."), false, root.__followDeferredMessageId)
		}
	}

	function __endDeferral() {
		root.__followDeferred = false
		PopupManager.closeMessage(root.__followDeferredMessageId)
	}

	// Another tab refreshed the session: its tokens are taken over, a second refresh is not needed
	function __adoptRotatedBrowserTokens() {
		let stored = root.__storedBrowserSession()
		let ownClaims = root.__readTokenClaims(root.getAccessToken())
		if (!stored || !stored.isOwn || !stored.refreshToken || stored.accessToken === root.getAccessToken() ||
				stored.expiresAt <= (ownClaims.exp || 0))
			return false

		root.__takeStoredTokens(stored.accessToken, stored.refreshToken)
		root.__permissionsInFlight = false
		root.refreshPermissions()
		return true
	}

	// Tokens read from the storage of the browser are not written back: another tab may be storing newer ones
	function __takeStoredTokens(accessToken, refreshToken) {
		root.userTokenProvider.accessToken = accessToken
		root.userTokenProvider.refreshToken = refreshToken
		root.setAccessToken(accessToken)
		root.setRefreshToken(refreshToken)
		root.__rememberStoredRefreshToken(refreshToken)
		if (Qt.platform.os === "web"){
			XMLHttpRequest.QMLAuthToken = accessToken
			XMLHttpRequest.QMLAuthRefreshToken = refreshToken
		}
	}

	function __rememberStoredRefreshToken(refreshToken) {
		root.__loginSettingsLoading = true
		root.storedRefreshToken = refreshToken
		root.__loginSettingsLoading = false
	}

	function __checkBrowserSession() {
		if (!root.isLoggedIn() || !root.__browserSessionStored || root.__refreshInProgress || root.__tenantSwitchInProgress)
			return

		if (!root.__checkSharedSession())
			return

		if (root.__adoptRotatedBrowserTokens())
			Events.sendEvent("AccessTokenRefreshed", {})
	}

	// null denotes a different or unidentifiable writer. A login name alone
	// cannot distinguish two sessions of the same account.
	function __sharedRefreshToken() {
		let local = root.userTokenProvider.refreshToken
		if (Qt.platform.os === "web" && !root.rememberMe)
			return local
		// The same session, whatever another tab has not written yet
		let stored = root.__storedBrowserSession()
		if (stored && stored.isOwn)
			return stored.refreshToken || local
		let localAccess = root.getAccessToken()
		let browserToken = String(root.storage.value("refreshToken", ""))
		let browserAccess = String(root.storage.value("accessToken", ""))
		if (root.__browserSessionStored && !browserAccess)
			return null
		if ((browserToken || browserAccess) &&
				(root.storage.value("userId", root.getUserId()) !== root.getUserId() ||
				root.storage.value("tenantId", root.currentTenantId) !== root.currentTenantId))
			return null

		let browserChanged = (browserAccess && browserAccess !== localAccess) || (browserToken && browserToken !== local)
		let key = browserChanged ? root.__sessionKey(localAccess) : ""
		if (browserChanged && (!key || key !== root.__sessionKey(browserAccess)))
			return null

		if (!root.rememberMe)
			return browserToken || local

		let remembered = String(root.storage.value("Login_storedRefreshToken", ""))
		if (!remembered)
			return root.storedRefreshToken ? null : browserToken || local

		let login = String(root.storage.value("Login_lastUser", ""))
		if (login && login !== root.userTokenProvider.login)
			return null
		if (remembered !== local) {
			key = key || root.__sessionKey(localAccess)
			if (!key || key !== root.storage.value("Login_sessionKey", ""))
				return null
		}
		return browserToken || remembered
	}

	function __checkSharedSession() {
		if (!root.isLoggedIn() || root.__sharedRefreshToken() !== null)
			return true
		// The answer belongs to the session before: it is dropped, the session goes on
		if (root.__followBrowserSession())
			return false
		root.__endLocalSession(qsTr("The signed-in session has changed. Please sign in again."), false)
		return false
	}

	function __readRefreshToken() {
		root.__syncLoginSettings()
		let token = root.__sharedRefreshToken()
		if (token === null && !root.__followBrowserSession())
			root.__endLocalSession(qsTr("The signed-in session has changed. Please sign in again."), false)
		return token
	}

	function __adoptStoredRefreshToken(token) {
		if (!token || token === root.userTokenProvider.refreshToken)
			return false
		root.userTokenProvider.refreshToken = token
		root.setRefreshToken(token)
		return true
	}

	function __startRefresh() {
		let token = root.__readRefreshToken()
		if (token === null)
			return
		root.__refreshInProgress = true
		root.__adoptStoredRefreshToken(token)
		root.__sendBound(root.refreshTokenGqlSender)
	}

	// The access token is refreshed before it expires: requests and subscriptions are not refused for it first
	function __refreshAhead() {
		if (root.__refreshInProgress || root.__tenantSwitchInProgress || !root.userTokenProvider.refreshToken || root.userTokenProvider.refreshToken === "") {
			return
		}

		// Another tab was first
		if (root.__adoptRotatedBrowserTokens()) {
			Events.sendEvent("AccessTokenRefreshed", {})
			return
		}

		root.__startRefresh()
	}

	// The lifetime (s) of an access token as its issuer wrote it, 0 when it does not tell it
	// The claims of an access token, null when it is no JWT
	function __readTokenClaims(token) {
		let parts = String(token).split(".")
		if (parts.length < 2) {
			return null
		}

		let payload = parts[1].replace(/-/g, "+").replace(/_/g, "/")
		while (payload.length % 4 !== 0) {
			payload += "="
		}

		try {
			return JSON.parse(Qt.atob(payload))
		}
		catch (e) {
			return null
		}
	}

	// Due when the part of its lifetime is used. A token kept from before (a reloaded page) may have little left:
	// then soon. Never later than the part of the lifetime from now, whatever the clock of the client says
	function __scheduleRefreshAhead(token) {
		let claims = root.__readTokenClaims(token)
		let lifetime = (claims && claims.exp && claims.iat) ? claims.exp - claims.iat : 0
		if (lifetime <= 0) {
			root.__refreshAheadTimer.stop()
			return
		}

		let dueMs = (claims.exp - lifetime * (1 - root.refreshAheadRatio)) * 1000 - Date.now()
		let interval = Math.min(lifetime * 1000 * root.refreshAheadRatio, dueMs)
		// Tabs with the same token do not refresh at the same moment: the first one stores the tokens for all
		if (root.followsBrowserSession)
			interval -= Math.random() * Math.min(lifetime * 100, 15000)
		root.__refreshAheadTimer.interval = Math.max(1000, interval)
		root.__refreshAheadTimer.restart()
	}

	function completeTokenRefresh(ok) {
		if (!root.__refreshInProgress)
			return

		if (!ok) {
			root.__refusedRefreshTimer.stop()
			// Another tab refreshed the session at the same moment and stored its tokens
			if (root.__adoptRotatedBrowserTokens()) {
				root.completeTokenRefresh(true)
				return
			}
			let token = root.__readRefreshToken()
			if (token === null)
				return
			// Tabs of a browser share the stored session: another tab rotated the refresh token, the refresh is asked again with its one
			if (root.__adoptStoredRefreshToken(token)) {
				console.warn("Auth: refresh token rotated elsewhere meanwhile — refreshed again with the stored one")
				root.__sendBound(root.refreshTokenGqlSender)
				return
			}

			// The other tab may not have its answer yet: looked for again before the session ends
			if (root.__storedBrowserSession() && root.__refusedRefreshChecks < 3) {
				root.__refusedRefreshChecks++
				root.__refusedRefreshTimer.restart()
				return
			}

			// Session/refresh rejected by server → logout.
			console.warn("Auth: refresh failed — logout")
			root.__endLocalSession(qsTr("Your session has expired. Please sign in again."), true)
			return
		}

		root.__refreshInProgress = false
		root.__refusedRefreshChecks = 0
		console.log("Auth: refresh succeeded")
		// Re-register WS subscriptions that failed with the old access token.
		Events.sendEvent("AccessTokenRefreshed", {})

		root.__retryPendingRequests()
		// The organization was closed meanwhile, and these tokens are still of it, whoever refreshed them: asked again to leave it
		if (root.__tenantRemovalSwitchInProgress && !root.__refreshInProgress) {
			root.__sendRemovalRefresh()
			return
		}
		if (!root.__tenantSwitchInProgress)
			root.__startPendingTenantSwitch()
	}

	function __retryPendingRequests() {
		var queue = root.__pendingRetryQueue
		root.__pendingRetryQueue = []
		let retries = root.__recentRetries.slice()
		for (var i = 0; i < queue.length; i++) {
			var item = queue[i]
			if (item.generation !== root.__sessionGeneration) {
				root.__dropRequest(item.gqlRequestRef)
				continue
			}
			retries.push({"gqlData": item.gqlData, "requestId": item.requestId, "gqlRequestRef": item.gqlRequestRef, "time": Date.now()})
			try {
				// Sent again as it was, with the headers of its sender (the permission path decides the answer) and the new token
				if (item.gqlRequestRef && item.gqlData !== undefined && item.gqlData !== null) {
					if (item.gqlRequestRef.sessionOwner)
						item.gqlRequestRef.accessToken = root.getAccessToken()
					if (item.gqlRequestRef.responseContext !== undefined)
						item.gqlRequestRef.setGqlQuery(item.gqlData, item.gqlHeaders, item.gqlRequestRef.responseContext)
					else
						item.gqlRequestRef.setGqlQuery(item.gqlData, item.gqlHeaders)
				}
			} catch (e) {
				// One stale/destroyed sender (e.g. the view that issued it was closed while
				// the refresh was in flight) must not abort the rest of this batch's retries.
				console.warn("Auth: dropped a queued retry — original request sender no longer valid:", e)
			}
		}
		root.__recentRetries = retries
	}

	// The server could not answer the refresh: the session is kept, the refusals wait, the refresh is asked again
	function __onRefreshUnreachable() {
		if (!root.__refreshInProgress)
			return

		root.__refreshInProgress = false
		console.warn("Auth: refresh could not reach the server — asked again in", root.refreshRetryInterval, "ms")
		root.__refreshRetryTimer.restart()
	}

	// A remembered session could not be restored: the sign-in is shown; a refused refresh token is forgotten
	function __finishRestoreWithoutSession(isRefused) {
		if (isRefused) {
			root.clearRefreshToken()
		}

		root.superuserExistResult(root.__restoreStatus, root.__restoreError)
	}

	property Connections __applicationInfoConnections: Connections {
		target: ApplicationInfoProvider;

		function onUserModeReceived(userMode){
			root.userModeChanged(userMode);
		}

		function onSuperuserExistResult(status, error){
			// The session-restore probe below must only run for a fresh, logged-out
			// check. ApplicationInfoProvider can also refresh in the background while
			// already logged in (e.g. on WebSocket reconnect); re-running it here
			// would risk clobbering an active session.
			if (status === "EXISTS" && !root.isLoggedIn()){
				if (Qt.platform.os === "web"){
					// An opted-out login must not be restored from persisted session data.
					let token = root.rememberMe ? root.storage.value("accessToken", "") : "";
					if (token && token !== ""){
						root.readDataFromStorage()
						root.setAccessToken(root.getAccessToken())
						root.setRefreshToken(root.userTokenProvider.refreshToken)
						root.__restorePending = true
						root.refreshPermissions(function(){
							root.__restorePending = false
							root.loggedIn()
						})

						return;
					}

					// A tab signed out on its own leaves the session the other tabs still use
					if (root.storage.value("Login_rememberMe", "") !== "true")
						root.removeDataFromStorage();
				}

				// For both platforms, settings are loaded automatically via PlatformSettings
				// Try to restore session with refresh token if available
				if (root.rememberMe && root.storedRefreshToken !== "" && root.lastUser !== "") {
					// Told on when the session cannot be restored: the application shows the sign-in on it
					root.__restoreStatus = status
					root.__restoreError = error
					root.loginWithRefreshToken(root.lastUser, root.storedRefreshToken);
					return;
				}
			}

			root.superuserExistResult(status, error)
		}
	}
	
	property UserTokenProvider userTokenProvider: UserTokenProvider {
		productId: root.productId;
		systemUseNotificationAccepted: root.systemUseNotificationAccepted;
		onAccepted: {
			root.__endSessionWork()
			let claims = root.__readTokenClaims(accessToken)
			root.currentTenantId = claims && claims.tenantId ? claims.tenantId : ""
			root.currentTenantName = ""
			if (!root.rememberMe) {
				root.clearRefreshToken()
				if (Qt.platform.os === "web")
					root.removeDataFromStorage()
			}
			root.saveRefreshTokenIfRememberMe();

			if (isTokenGlobal){
				root.setAccessToken(accessToken);
				root.setRefreshToken(refreshToken);
			}

			root.refreshPermissions(function(){
				root.__startSession();
			});

			if (passwordExpiresInDays > 0){
				PopupManager.addWarningMessage(qsTr("Your password expires in %1 day(s). Please change it in your profile.").arg(passwordExpiresInDays), true);
				passwordExpiresInDays = 0;
			}
		}
		
		onFailed: {
			root.loginFailed(message || "");
		}

		onPasswordExpired: {
			root.passwordChangeRequired();
		}

		onMfaRequired: {
			root.mfaRequired();
		}

		onMfaSetupRequired: {
			root.mfaSetupRequired();
		}

		onExternalProviderRequired: {
			root.externalProviderRequired(providerId, providerName);
		}
	}
	
	function readDataFromStorage(){
		if (root.isLoggedIn())
			return
		root.__browserSessionStored = true
		userTokenProvider.accessToken = storage.value("accessToken", "");
		userTokenProvider.refreshToken = storage.value("refreshToken", "");
		userTokenProvider.userId = storage.value("userId", "");
		userTokenProvider.login = storage.value("login", "");
		userTokenProvider.systemId = storage.value("systemId", "");
		userTokenProvider.productId = storage.value("productId", "");
		userTokenProvider.permissions = normalizePermissions(storage.value("permissions", ""));
		userTokenProvider.isSuperuser = storage.value("isSuperuser", "") === "true";
		root.currentTenantId = storage.value("tenantId", "");
		root.currentTenantName = storage.value("tenantName", "");
	}
	
	function notifyOrganizationsChanged(){
		root.organizationsChanged();
	}

	// The name of the current organization as the server reports it now, e.g. after a rename
	function updateCurrentTenantName(tenantName){
		if (root.currentTenantId === "" || root.currentTenantName === tenantName){
			return;
		}

		root.currentTenantName = tenantName;
		if (Qt.platform.os === "web" && root.__browserSessionStored && root.__checkSharedSession())
			storage.setValue("tenantName", tenantName);
	}

	function saveDataToStorage(){
		if (!root.rememberMe)
			return
		root.__browserSessionStored = true
		storage.setValue("accessToken", userTokenProvider.accessToken);
		storage.setValue("refreshToken", userTokenProvider.refreshToken);
		storage.setValue("userId", userTokenProvider.userId);
		storage.setValue("login", userTokenProvider.login);
		storage.setValue("systemId", userTokenProvider.systemId);
		storage.setValue("productId", userTokenProvider.productId);
		storage.setValue("permissions", normalizePermissions(userTokenProvider.permissions).join(';'));
		storage.setValue("isSuperuser", userTokenProvider.isSuperuser ? "true" : "false");
		storage.setValue("tenantId", root.currentTenantId);
		storage.setValue("tenantName", root.currentTenantName);
	}
	
	function removeDataFromStorage(){
		storage.remove("refreshToken");
		storage.remove("accessToken");
		storage.remove("userId");
		storage.remove("login");
		storage.remove("systemId");
		storage.remove("productId");
		storage.remove("permissions");
		storage.remove("isSuperuser");
		storage.remove("tenantId");
		storage.remove("tenantName");
	}

	function saveRefreshTokenIfRememberMe(){
		if (root.rememberMe) {
			root.__loginSettingsLoading = true
			root.storedRefreshToken = userTokenProvider.refreshToken;
			root.lastUser = userTokenProvider.login;
			root.__loginSettingsLoading = false
			root.saveLoginSettings()
		}
		if (root.followsBrowserSession)
			root.saveDataToStorage()
	}

	function clearRefreshToken(){
		root.__loginSettingsLoading = true
		root.storedRefreshToken = "";
		root.lastUser = "";
		root.rememberMe = false;
		root.__loginSettingsLoading = false
		root.saveLoginSettings()
	}

	function loginWithRefreshToken(userName, refreshToken){
		if (root.isLoggedIn())
			return
		root.__sessionGeneration++
		refreshTokenForLoginGqlSender.userName = userName;
		refreshTokenForLoginGqlSender.refreshToken = refreshToken;
		if (root.__checkRestoreSettings())
			root.__sendBound(refreshTokenForLoginGqlSender);
	}

	function __checkRestoreSettings() {
		if (!root.rememberMe)
			return true
		root.__syncLoginSettings()
		if (root.storage.value("Login_storedRefreshToken", "") !== refreshTokenForLoginGqlSender.refreshToken ||
				root.storage.value("Login_lastUser", "") !== refreshTokenForLoginGqlSender.userName) {
			root.__finishRestoreWithoutSession(false)
			return false
		}
		return true
	}

	function updateSuperuserModel(){
		ApplicationInfoProvider.updateModel();
	}

	function updateUserManagementModel(){
		ApplicationInfoProvider.updateModel();
	}
	
	function loggedUserIsSuperuser(){
		return userTokenProvider.isSuperuser;
	}
	
	function getLoggedUserId(){
		return userTokenProvider.login;
	}
	
	function getPermissions(){
		return userTokenProvider.permissions;
	}
	
	function getSystemId(){
		return userTokenProvider.systemId;
	}
	
	function logout(){
		// Signing out ends the session of the browser, also when another tab has replaced it a moment ago
		root.__followBrowserSession(true)
		// The session ends at the server too, or its refresh token and its subscriptions keep working there.
		// Sent before the local token is cleared: every runtime takes the token while the request is made
		if (root.userTokenProvider.accessToken !== ""){
			root.__syncLoginSettings()
			let token = root.__sharedRefreshToken()
			root.__sendLogout(root.getAccessToken(), token || root.userTokenProvider.refreshToken)
		}

		root.logoutForce()
	}

	function __sendLogout(accessToken, refreshToken) {
		root.__logoutToken = accessToken
		if (refreshToken)
			root.__sendBound(root.logoutGqlSender, null, refreshToken)
		else
			root.__sendWithoutAccessToken(root.logoutGqlSender)
		root.__logoutToken = ""
	}

	// The session came from an external provider: the provider ends its own session too (single logout)
	function __openProviderLogout(logoutUrl) {
		let url = String(logoutUrl)
		if (url.indexOf("https://") === 0 || url.indexOf("http://") === 0)
			Qt.openUrlExternally(url)
	}

	function __endSessionWork() {
		root.__sessionGeneration++
		root.__browserSessionStored = false
		root.__permissionsRefreshCallbacks = []
		root.__permissionsInFlight = false
		root.__permissionsRetried = false
		root.__refreshInProgress = false
		root.__refreshRetryTimer.stop()
		root.__refusedRefreshTimer.stop()
		root.__refusedRefreshChecks = 0
		root.__endDeferral()
		root.__tenantRemovalSwitchInProgress = false
		root.__removalRefreshSent = false
		root.__organizationRefused = false
		root.__restorePending = false
		root.organizationClosedByUser = ""
		root.__tenantSwitchInProgress = false
		root.__switchAwaitingPermissions = false
		root.__authFailedDuringSwitch = false
		root.__hasPendingTenantSwitch = false
		root.__pendingTenantId = ""
		root.__activationTenantId = ""
		root.__loginOrganizationPending = false
		root.__recentRetries = []
		root.__dropPendingRequests()
	}

	// After an interactive sign-in the user chooses the organization to work in; a restored session keeps its own
	function __startSession() {
		if (root.tenantsEnabled && root.currentTenantId === "" && root.organizationChooser) {
			root.organizationChooser.chooseOrganization(root.userTokenProvider.userId)
			return
		}

		root.loggedIn()
	}

	// tenantId: the organization chosen at sign-in, empty for the personal space
	function enterOrganization(tenantId) {
		// Signed out while the choice was open
		if (root.userTokenProvider.accessToken === "")
			return

		if (!tenantId || tenantId === root.currentTenantId) {
			root.loggedIn()
			return
		}

		root.__loginOrganizationPending = true
		root.selectTenant(tenantId)
	}

	function __loginOrganizationKey() {
		return "Login_organization_" + root.userTokenProvider.userId
	}

	// The remembered choice of this user on this device: an organization id, "personal" or empty
	function rememberedLoginOrganization() {
		if (root.userTokenProvider.userId === "")
			return ""

		let value = root.storage.value(root.__loginOrganizationKey(), "")
		return value ? String(value) : ""
	}

	function rememberLoginOrganization(tenantId) {
		if (root.userTokenProvider.userId === "")
			return

		root.storage.setValue(root.__loginOrganizationKey(), tenantId ? tenantId : "personal")
		root.organizationsChanged()
	}

	function forgetLoginOrganization() {
		if (root.userTokenProvider.userId === "")
			return

		root.storage.setValue(root.__loginOrganizationKey(), "")
		root.organizationsChanged()
	}
	
	// reasonMessage: optional user-facing explanation for forced logout (session expiry, etc.).
	// Voluntary logout() leaves it empty so no popup is shown.
	function logoutForce(reasonMessage){
		root.__syncLoginSettings()
		root.__endLocalSession(reasonMessage, root.__sharedRefreshToken() !== null)
	}

	function __endLocalSession(reasonMessage, ownsSession) {
		let ownsBrowserStorage = ownsSession && root.__browserSessionStored
		let ownsSettings = ownsSession && (!root.storage.value("Login_storedRefreshToken", "") || root.rememberMe)
		root.__endSessionWork()
		PopupManager.closeMessage(root.__organizationClosedMessageId)
		// Stays until the next sign-in: the session may end while nobody looks at the screen
		if (reasonMessage && reasonMessage !== ""){
			let message = root.canSwitchTenantImplicitly(false) ? reasonMessage
					: reasonMessage + " " + qsTr("Changes that were not saved may be lost.")
			PopupManager.addWarningMessage(message, false, root.__sessionEndedMessageId)
		}

		userTokenProvider.login = ""
		userTokenProvider.userId = ""
		userTokenProvider.accessToken = ""
		userTokenProvider.refreshToken = ""
		userTokenProvider.systemId = ""
		userTokenProvider.permissions = []
		userTokenProvider.isSuperuser = false
		currentTenantId = ""
		currentTenantName = ""
		// The next user reads and accepts the system use notification again
		systemUseNotificationAccepted = false
		pendingInvitations = []
		pendingInvitationsCount = 0
		setAccessToken("");
		setRefreshToken("");
		
		if (ownsBrowserStorage && Qt.platform.os === "web"){
			removeDataFromStorage();
		}
		
		// Clear rememberMe state via PlatformSettings
		if (ownsSettings)
			clearRefreshToken();
		else {
			root.__loginSettingsLoading = true
			root.rememberMe = false
			root.lastUser = ""
			root.storedRefreshToken = ""
			root.__loginSettingsLoading = false
		}
		
		loggedOut();
	}
	
	function getAccessToken(){
		return userTokenProvider.accessToken;
	}

	function setAccessToken(token){
		if (userTokenProvider.isTokenGlobal){
			userTokenProvider.authorizationGqlModel.SetGlobalAccessToken(token);
		}
	}
	
	function setRefreshToken(token){
		if (userTokenProvider.isTokenGlobal){
			userTokenProvider.authorizationGqlModel.SetRefreshToken(token);
		}
	}
	
	// Code of the second factor sent with the next login; the page sets it when the server asks for it
	property string mfaCode: ""

	function login(login, password){
		root.__sessionGeneration++
		userTokenProvider.authorization(login, password, root.mfaCode)
		root.mfaCode = ""
	}
	
	function getUserMode(){
		return ApplicationInfoProvider.userMode;
	}
	
	function getUserId(){
		return userTokenProvider.userId
	}

	function getTenantId(){
		return currentTenantId
	}

	// The user is no longer a member of the organization of the session: the session goes on without an organization
	function __leaveRemovedTenant(tenantId, userId) {
		if (userId !== root.userTokenProvider.userId)
			return

		// Left or removed by the user: where they did it says so
		let message = tenantId === root.organizationClosedByUser ? ""
				: qsTr("You are no longer a member of \"%1\". You work in your personal space now.").arg(root.currentTenantName)
		root.leaveClosedOrganization(tenantId, message)
	}

	// The user leaves, removes or deactivates the organization (empty: no longer): its notification is not told again.
	// message: told once the session goes on without it, whatever told of its end first; empty when it is told where the user did it.
	function setOrganizationClosedByUser(tenantId, message) {
		root.organizationClosedByUser = tenantId || ""
		root.__closedByUserMessage = message || ""
	}

	// The organization of the session was removed or left: the session goes on without an organization.
	// Its token is refused from now on, also to switch: the refresh opens the session without it, as the server
	// continues a session whose organization is closed to its user. message: told to the user, empty for none.
	function leaveClosedOrganization(tenantId, message) {
		if (!tenantId || tenantId !== root.currentTenantId || root.__tenantRemovalSwitchInProgress)
			return

		root.__tenantRemovalSwitchInProgress = true
		root.__removalRefreshSent = false
		// The notification of the ended membership says the same as the session: it does not pop up as well
		Events.sendEvent("NotificationTold", {"typeId": "imtauth.MembershipEnded", "subjectId": tenantId})
		root.__tellClosedOrganization(message)
		// A refresh under way is answered first: still in the organization, the refresh is asked again
		if (!root.__refreshInProgress)
			root.__sendRemovalRefresh()
	}

	// Refused as Forbidden inside an organization: it may be closed to the user meanwhile, and its notification does not
	// reach a session refused with it. The refresh tells: the session goes on without the organization, or it ends.
	// Returns false when there is nothing to ask: the session ends at once.
	function __leaveRefusedOrganization() {
		if (root.__tenantRemovalSwitchInProgress)
			return true
		if (root.currentTenantId === "" || !root.userTokenProvider.refreshToken)
			return false

		console.warn("Auth: refused inside the organization — asking for a session without it")
		root.__organizationRefused = root.currentTenantId !== root.organizationClosedByUser
		root.leaveClosedOrganization(root.currentTenantId, "")
		return true
	}

	// A selection made with the token of the closed organization is refused: the refresh opens the session without it
	function __onTenantSelectionRefused(message) {
		if (!root.__tenantRemovalSwitchInProgress)
			root.__reportTenantSelectionFailure(message)
		root.__completeTenantSwitch()
	}

	function __sendRemovalRefresh() {
		root.__removalRefreshSent = true
		root.__startRefresh()
	}

	// What the user is told when the session goes on without its organization, empty when it is told already
	function __getClosedOrganizationMessage() {
		if (root.currentTenantId === root.organizationClosedByUser)
			return root.__closedByUserMessage
		if (root.__tenantRemovalSwitchInProgress && !root.__organizationRefused)
			return ""
		return qsTr("The organization \"%1\" is no longer open to you. You work in your personal space now.").arg(root.currentTenantName)
	}

	// The documents of the organization close with it: unsaved work is lost, and this is told until the user has read it
	function __tellClosedOrganization(message) {
		if (!message)
			return
		if (root.canSwitchTenantImplicitly(false))
			PopupManager.addInfoMessage(message, true, root.__organizationClosedMessageId, {"plainText": true})
		else
			PopupManager.addWarningMessage(message + " " + qsTr("The changes you had not saved there are lost."), false,
					root.__organizationClosedMessageId, {"plainText": true})
	}

	// The server continued the session without its organization: removed, deactivated or left meanwhile
	function __continueWithoutOrganization(userSession) {
		root.__tellClosedOrganization(root.__getClosedOrganizationMessage())
		root.__refreshInProgress = false
		root.__tenantSwitchInProgress = true
		root.__adoptTenantSession(userSession)
	}

	// The session of another organization (or of none) replaces the current one; the work of the previous one is dropped
	// isStored: another tab stored the session, it is not written again
	function __adoptTenantSession(userSession, isStored) {
		root.__refusedRefreshChecks = 0
		root.__endDeferral()
		root.__sessionGeneration++
		root.__permissionsRefreshCallbacks = []
		root.__permissionsInFlight = false
		root.__permissionsRetried = false
		root.__switchAwaitingPermissions = true
		root.__dropPendingRequests()
		root.userTokenProvider.permissions = []
		root.__tenantRemovalSwitchInProgress = false
		root.__removalRefreshSent = false
		root.__organizationRefused = false
		root.organizationClosedByUser = ""
		// The callback that opens the application was dropped above: it opens when the switch is complete
		if (root.__restorePending) {
			root.__restorePending = false
			root.__loginOrganizationPending = true
		}
		root.userTokenProvider.accessToken = userSession.m_accessToken;
		root.userTokenProvider.refreshToken = userSession.m_refreshToken;
		root.currentTenantId = userSession.m_tenantId || "";
		root.currentTenantName = userSession.m_tenantName || "";

		root.setAccessToken(userSession.m_accessToken);
		root.setRefreshToken(userSession.m_refreshToken);
		if (isStored)
			root.__rememberStoredRefreshToken(userSession.m_refreshToken)
		else
			root.saveRefreshTokenIfRememberMe();

		if (Qt.platform.os === "web"){
			XMLHttpRequest.QMLAuthToken = userSession.m_accessToken
			XMLHttpRequest.QMLAuthRefreshToken = userSession.m_refreshToken
		}
		// The refusals so far were for the closed token
		root.__authFailedDuringSwitch = false
		// The subscriptions still hold the closed session and the previous organization
		Events.sendEvent("AccessTokenRefreshed", {})

		root.refreshPermissions(function(){
			if (!root.__loginOrganizationPending)
				root.tenantSelected(root.currentTenantId);
			root.__completeTenantSwitch()
			root.__continueTenantActivation()
		});
	}

	function selectTenant(tenantId){
		let normalizedTenantId = tenantId || ""
		if (__tenantSwitchInProgress || root.__refreshInProgress) {
			__pendingTenantId = normalizedTenantId
			__hasPendingTenantSwitch = true
			return
		}

		__tenantSwitchInProgress = true
		selectTenantInput.m_tenantId = normalizedTenantId
		root.__sendBound(selectTenantGqlSender, selectTenantInput)
	}

	// Activates the inactive organization and switches to it.
	function activateTenant(tenantId) {
		if (!tenantId)
			return

		root.__activationTenantId = tenantId
		if (root.currentTenantId !== "") {
			root.selectTenant("")
			return
		}

		root.__continueTenantActivation()
	}

	function __continueTenantActivation() {
		if (root.__activationTenantId === "" || root.currentTenantId !== "")
			return

		setTenantActiveInput.m_tenantId = root.__activationTenantId
		setTenantActiveInput.m_isActive = true
		root.__sendBound(setTenantActiveGqlSender, setTenantActiveInput)
	}

	function __reportTenantSelectionFailure(message) {
		root.__activationTenantId = ""
		root.tenantSelectionFailed(message)
		PopupManager.addErrorMessage(message !== "" ? qsTr("Unable to switch the organization: %1").arg(message) : qsTr("Unable to switch the organization"), true)
	}

	function __completeTenantSwitch() {
		__tenantSwitchInProgress = false
		root.__switchAwaitingPermissions = false
		// Refused after the new token was taken over, or the switch failed: the token is refreshed
		if (root.__authFailedDuringSwitch) {
			root.__authFailedDuringSwitch = false
			root.handleAuthFailure("", null)
		}

		// The organization chosen at sign-in is entered, or could not be: the application opens in the session there is
		if (root.__loginOrganizationPending) {
			root.__loginOrganizationPending = false
			root.loggedIn()
		}

		root.__startPendingTenantSwitch()
	}

	function __startPendingTenantSwitch() {
		if (!__hasPendingTenantSwitch || root.__refreshInProgress)
			return

		let tenantId = __pendingTenantId
		__pendingTenantId = ""
		__hasPendingTenantSwitch = false
		if (tenantId !== root.currentTenantId)
			root.selectTenant(tenantId)
	}

	function isStrongUserManagement(){
		return ApplicationInfoProvider.userMode === "STRONG_USER_MANAGEMENT";
	}

	function isSimpleUserManagement(){
		return ApplicationInfoProvider.userMode === "NO_USER_MANAGEMENT" || ApplicationInfoProvider.userMode === "OPTIONAL_USER_MANAGEMENT";
	}
	
	function changePassword(userId, oldPassword, newPassword){
		changePasswordInput.m_login = userId;
		changePasswordInput.m_oldPassword = oldPassword;
		changePasswordInput.m_newPassword = newPassword;
		changePasswordGqlSender.send(changePasswordInput);
	}
	
	function registerUser(userData){
		registerUserInput.m_userData = userData;
		registerUserRequestSender.send(registerUserInput)
	}

	function setLoginData(refreshToken, accessToken, userId, login, systemId, permissions, isSuperuser){
		userTokenProvider.setLoginData(refreshToken, accessToken, userId, login, systemId, permissions, isSuperuser)
	}

	property RegisterUserInput registerUserInput: RegisterUserInput {
		m_productId: root.productId;
	}
	
	property GqlSdlRequestSender registerUserRequestSender: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		requestType: 1; // Mutation
		gqlCommandId: ImtauthUsersSdlCommandIds.s_registerUser;

		sdlObjectComp: Component {
			RegisterUserPayload {
				onFinished: {
					if (m_id != ""){
						PopupManager.addSuccessMessage(qsTr("The user has been successfully registered"), true);
						root.registerSuccessfully();
					}
					else if (m_registrationId != ""){
						root.registrationConfirmationRequired(m_registrationId);
					}
					else{
						root.registerFailed(m_message, m_violatedRules);
					}

				}
			}
		}

		function onError(message, type) {
			console.warn("Auth: registerUser request error:", message, type);
			root.registerFailed(message, []);
		}
	}
	
	function confirmRegistration(registrationId, code){
		confirmRegistrationInput.m_registrationId = registrationId;
		confirmRegistrationInput.m_code = code;
		confirmRegistrationRequestSender.send(confirmRegistrationInput);
	}

	property ConfirmRegistrationInput confirmRegistrationInput: ConfirmRegistrationInput {}

	property GqlSdlRequestSender confirmRegistrationRequestSender: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		requestType: 1; // Mutation
		gqlCommandId: ImtauthUsersSdlCommandIds.s_confirmRegistration;

		sdlObjectComp: Component {
			ConfirmRegistrationPayload {
				onFinished: {
					if (m_success){
						PopupManager.addSuccessMessage(qsTr("The user has been successfully registered"), true);
						root.registerSuccessfully();
					}
					else{
						root.registrationConfirmationFailed(m_message);
					}
				}
			}
		}

		function onError(message, type) {
			console.warn("Auth: confirmRegistration request error:", message, type);
			root.registrationConfirmationFailed(message);
		}
	}

	property ChangePasswordInput changePasswordInput : ChangePasswordInput {}
	property GqlSdlRequestSender changePasswordGqlSender: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		id: changePasswordRequestSender;
		gqlCommandId: ImtauthUsersSdlCommandIds.s_changePassword;
		
		sdlObjectComp: Component {
			ChangePasswordPayload {
				onFinished: {
					if (m_success){
						PopupManager.addSuccessMessage(qsTr("Password changed successfully"), true);
						root.changePasswordSuccessfully();
					}
					else{
						root.changePasswordFailed(m_message, m_violatedRules);
					}
				}
			}
		}

		function onError(message, type) {
			console.warn("Auth: changePassword request error:", message, type);
			root.changePasswordFailed(message, []);
		}
	}

	property GqlSdlRequestSender logoutGqlSender: GqlSdlRequestSender {
		id: logoutSender
		permissionPath: root.permissionPath
		requestType: 1;
		reportMissingAnswer: false
		gqlCommandId: ImtauthAuthorizationSdlCommandIds.s_logout;
		// Without a refresh fallback, no reply can change the session.
		readonly property var sessionOwner: logoutSender
		readonly property bool detachedLogout: true
		inputObjectComp: Component {
			TokenInput {
				m_accessToken: root.__logoutToken;
			}
		}

		// The session it closes is named by this token, not by the one the client has now
		function getHeaders() {
			var headers = ({})
			headers[root.authenticationTokenHeaderId] = root.__logoutToken
			return headers
		}

		sdlObjectComp: Component {
			LogoutPayload {
				onFinished: {
					if (m_logoutUrl !== ""){
						root.__openProviderLogout(m_logoutUrl)
					}
				}
			}
		}

	}

	property GqlSdlRequestSender logoutRefreshGqlSender: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		requestType: 1;
		reportMissingAnswer: false
		gqlCommandId: ImtauthSessionsSdlCommandIds.s_refreshToken;

		property string refreshToken: ""

		inputObjectComp: Component {
			RefreshTokenInput {
				m_refreshToken: root.logoutRefreshGqlSender.refreshToken;
			}
		}


		function getHeaders() {
			return root.__emptyAuthTokenHeaders()
		}
	}

	property TokenInput getPermissionsInput: TokenInput {}
	property GqlSdlRequestSender getPermissionsGqlSender: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		requestType: 1;
		gqlCommandId: ImtauthAuthorizationSdlCommandIds.s_getPermissions;

		sdlObjectComp: Component {
			PermissionList {
				onFinished: {
					root.userTokenProvider.permissions = root.normalizePermissions(m_permissions);

					if (Qt.platform.os === "web"){
						root.storage.setValue("permissions", root.userTokenProvider.permissions.join(";"));
					}

					root.__completePermissionsRefresh();
				}
			}
		}

		function onError(message, type) {
			console.warn("Auth: getPermissions request error:", message, type)
			// A session kept from before may be of an organization closed meanwhile: the refresh continues it without the
			// organization, or the permissions are asked once more
			if (root.__restorePending && root.currentTenantId !== "" && !root.__permissionsRetried && root.userTokenProvider.refreshToken) {
				root.__permissionsRetried = true
				root.__permissionsInFlight = false
				if (!root.__refreshInProgress)
					root.__startRefresh()
				return
			}
			root.userTokenProvider.permissions = []
			root.__completePermissionsRefresh()
		}
	}
	
	property GqlSdlRequestSender refreshTokenGqlSender: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		requestType: 1;
		gqlCommandId: ImtauthSessionsSdlCommandIds.s_refreshToken;
		inputObjectComp: Component {
			RefreshTokenInput {
				m_refreshToken: root.userTokenProvider.refreshToken;
			}
		}
		
		sdlObjectComp: Component {
			RefreshTokenPayload {
				onFinished: {
					// Signed out while it was under way: the answer must not sign in again
					if (!root.__refreshInProgress){
						return;
					}

					if (m_ok && m_userSession){
						root.__syncLoginSettings()
						if (!root.__checkSharedSession())
							return
						let refreshedTenantId = m_userSession.m_tenantId || ""
						// The organization is closed to the user: the server continued the session without it
						if (refreshedTenantId === "" && root.currentTenantId !== "" && m_userSession.m_userId === root.userTokenProvider.userId) {
							root.__continueWithoutOrganization(m_userSession)
							return
						}
						let isRemovalRefreshDue = root.__tenantRemovalSwitchInProgress && refreshedTenantId === root.currentTenantId
						if (isRemovalRefreshDue && root.__removalRefreshSent) {
							// The server did not continue the session without the organization
							root.logoutForce(root.__organizationRefused ? qsTr("Access denied. Please sign in again.")
									: qsTr("The current organization was removed. Please sign in again."))
							return
						}
						let key = root.__sessionKey(root.getAccessToken())
						if (m_userSession.m_userId !== root.userTokenProvider.userId ||
								(m_userSession.m_tenantId || "") !== root.currentTenantId ||
								(key && key !== root.__sessionKey(m_userSession.m_accessToken))) {
							root.logoutForce(qsTr("The signed-in session has changed. Please sign in again."))
							return
						}
						root.userTokenProvider.accessToken = m_userSession.m_accessToken;
						root.userTokenProvider.refreshToken = m_userSession.m_refreshToken;
						root.currentTenantId = m_userSession.m_tenantId || "";
						root.currentTenantName = m_userSession.m_tenantName || "";

						root.setAccessToken(m_userSession.m_accessToken);
						root.setRefreshToken(m_userSession.m_refreshToken);

						if (Qt.platform.os === "web"){
							XMLHttpRequest.QMLAuthToken = m_userSession.m_accessToken
							XMLHttpRequest.QMLAuthRefreshToken = m_userSession.m_refreshToken
						}

						root.saveRefreshTokenIfRememberMe();
						root.__permissionsInFlight = false
						root.refreshPermissions();
						root.completeTokenRefresh(true);
					}
					else {
						root.completeTokenRefresh(false);
					}
				}
			}
		}

		function getHeaders() {
			return root.__emptyAuthTokenHeaders()
		}

		onFinished: {
			if (status < 0)
				root.completeTokenRefresh(false);
		}

		// Refused as Unauthorized: the refresh token is not accepted
		function onAuthorizationLost() {
			root.completeTokenRefresh(false);
		}

		function onError(message, type, transportState) {
			console.warn("Auth: refreshToken request error:", message, type)
			// No modal dialog: a server out of reach keeps the session, any other failure ends it
			if (transportState === "Error"){
				root.__onRefreshUnreachable();
			}
			else{
				root.completeTokenRefresh(false);
			}
		}
	}

	property GqlSdlRequestSender refreshTokenForLoginGqlSender: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		requestType: 1;
		gqlCommandId: ImtauthSessionsSdlCommandIds.s_refreshToken;
	
		property string userName: ""
		property string refreshToken: ""

		function getHeaders() {
			return root.__emptyAuthTokenHeaders()
		}
		
		inputObjectComp: Component {
			RefreshTokenInput {
				m_refreshToken: root.refreshTokenForLoginGqlSender.refreshToken;
			}
		}
		
		sdlObjectComp: Component {
			RefreshTokenPayload {
				onFinished: {
					if (m_ok && m_userSession){
						// Successfully restored session with refresh token
						root.userTokenProvider.accessToken = m_userSession.m_accessToken;
						root.userTokenProvider.refreshToken = m_userSession.m_refreshToken;
						root.userTokenProvider.userId = m_userSession.m_userId;
						root.userTokenProvider.login = root.refreshTokenForLoginGqlSender.userName;
						root.userTokenProvider.isSuperuser = m_userSession.m_isSuperuser === true;
						root.currentTenantId = m_userSession.m_tenantId || "";
						root.currentTenantName = m_userSession.m_tenantName || "";
						
						root.setAccessToken(m_userSession.m_accessToken);
						root.setRefreshToken(m_userSession.m_refreshToken);
						
						// Save updated refresh token
						root.saveRefreshTokenIfRememberMe();

						root.refreshPermissions(function(){
							root.loggedIn();
						});
					}
					else {
						// The remembered refresh token expired or was revoked
						root.__finishRestoreWithoutSession(true);
					}
				}
			}
		}

		onFinished: {
			// A failed request: the remembered token is kept when the server could not be reached
			if (status < 0){
				root.__finishRestoreWithoutSession(root.refreshTokenForLoginGqlSender.state !== "Error");
			}
		}

		function onAuthorizationLost() {
			root.__finishRestoreWithoutSession(true);
		}

		function onError(message, type, transportState) {
			root.__finishRestoreWithoutSession(transportState !== "Error")
		}
	}

	property SelectTenantInput selectTenantInput: SelectTenantInput {}
	property GqlSdlRequestSender selectTenantGqlSender: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		requestType: 1;
		gqlCommandId: ImtauthSessionsSdlCommandIds.s_selectTenant;

		sdlObjectComp: Component {
			SelectTenantPayload {
				onFinished: {
					if (m_ok && m_userSession){
						root.__syncLoginSettings()
						if (!root.__checkSharedSession())
							return
						if (m_userSession.m_userId !== root.userTokenProvider.userId ||
								(m_userSession.m_tenantId || "") !== root.selectTenantInput.m_tenantId) {
							root.logoutForce(qsTr("The signed-in session has changed. Please sign in again."))
							return
						}
						root.__adoptTenantSession(m_userSession)
					}
					else{
						root.__onTenantSelectionRefused(m_errorMessage || "")
					}
				}
			}
		}

		function onError(message, type) {
			root.__onTenantSelectionRefused(message || "")
		}

		function onAuthorizationLost() {
			root.selectTenantGqlSender.onError(qsTr("The organization selection was refused."), "")
		}
	}

	property SetTenantActiveInput setTenantActiveInput: SetTenantActiveInput {}
	property GqlSdlRequestSender setTenantActiveGqlSender: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		requestType: 1
		gqlCommandId: ImtauthTenantsSdlCommandIds.s_setTenantActive

		sdlObjectComp: Component {
			SetTenantActivePayload {
				onFinished: {
					let tenantId = root.__activationTenantId
					root.__activationTenantId = ""
					if (m_success){
						root.selectTenant(tenantId)
					}
					else{
						PopupManager.addErrorMessage(m_errorMessage || qsTr("Unable to activate the organization"), true)
					}
				}
			}
		}

		function onError(message, type) {
			root.__activationTenantId = ""
			PopupManager.addErrorMessage(message || qsTr("Unable to activate the organization"), true)
		}
	}

	// --- Sign-in with external accounts ---
	// The provider page opens in the browser; the server receives its answer, this client polls for the result.
	// A browser opens a window only within a click, so the logins are prepared before: the click opens a ready URL.

	function loadSystemUseNotification(){
		root.systemUseNotificationLoading = true
		root.__sendWithoutAccessToken(systemUseNotificationGqlSender)
		// A request that could not be sent does not hold the sign-in
		if (systemUseNotificationGqlSender.state !== "Loading"){
			root.systemUseNotificationLoading = false
		}
	}

	function loadExternalLoginProviders(){
		if (!root.externalLoginEnabled){
			root.cancelExternalLogin()
			root.__clearPreparedLogins()
			root.externalLoginProviders = []
			root.externalLoginProvidersLoaded()
			return
		}

		root.__sendWithoutAccessToken(externalLoginProvidersGqlSender)
	}

	// The providers whose accounts can be linked to a user. An account of the server itself is the user, there is nothing to link.
	function getLinkableLoginProviders(){
		let result = []
		for (let i = 0; i < root.externalLoginProviders.length; i++){
			if (String(root.externalLoginProviders[i].type) !== "Account"){
				result.push(root.externalLoginProviders[i])
			}
		}

		return result
	}

	function loginWithExternalProvider(providerId){
		root.__beginExternalLogin(providerId, false)
	}

	function linkExternalAccount(providerId){
		root.__beginExternalLogin(providerId, true)
	}

	function cancelExternalLogin(){
		externalLoginPollTimer.stop()
		root.__externalLoginId = ""
		root.externalLoginInProgress = false
		root.externalLoginProviderId = ""
	}

	// Prepares a login for every offered provider: sign-in (isLink false) or linking to the signed-in user.
	function prepareExternalLogins(isLink){
		let queue = root.__prepareQueue.slice()
		let providers = isLink ? root.getLinkableLoginProviders() : root.externalLoginProviders
		for (let i = 0; i < providers.length; i++){
			let providerId = String(providers[i].id)
			if (!root.__isPrepareQueued(queue, providerId, isLink)){
				queue.push({ "providerId": providerId, "isLink": isLink })
			}
		}
		root.__prepareQueue = queue

		root.__prepareNextExternalLogin()
	}

	function __isPrepareQueued(queue, providerId, isLink){
		for (let i = 0; i < queue.length; i++){
			if (queue[i].providerId === providerId && queue[i].isLink === isLink){
				return true
			}
		}

		return false
	}

	function __prepareNextExternalLogin(){
		if (prepareExternalLoginGqlSender.state === "Loading" || root.__prepareQueue.length === 0){
			return
		}

		let queue = root.__prepareQueue.slice()
		let next = queue.shift()
		root.__prepareQueue = queue
		next.language = root.interfaceLanguage
		root.__preparingProvider = next

		prepareExternalLoginInput.m_providerId = next.providerId
		prepareExternalLoginInput.m_productId = root.productId
		prepareExternalLoginInput.m_link = next.isLink
		prepareExternalLoginInput.m_systemUseNotificationAccepted = root.systemUseNotificationAccepted

		if (next.isLink){
			prepareExternalLoginGqlSender.send(prepareExternalLoginInput)
		}
		else{
			root.__sendWithoutAccessToken(prepareExternalLoginGqlSender, prepareExternalLoginInput)
		}
	}

	function __storePreparedLogin(loginId, authorizationUrl){
		let prepared = root.__preparingProvider
		root.__preparingProvider = null

		if (prepared && prepared.language !== root.interfaceLanguage){
			root.__queueLogin(prepared.providerId, prepared.isLink)
		}
		else if (prepared && loginId !== "" && authorizationUrl !== ""){
			let logins = root.__preparedLogins.slice()
			logins.push({
				"providerId": prepared.providerId,
				"isLink": prepared.isLink,
				"loginId": loginId,
				"authorizationUrl": authorizationUrl,
				"preparedAt": Date.now()
			})
			root.__preparedLogins = logins
		}

		root.__prepareNextExternalLogin()
	}

	// Takes the prepared login of the provider; one older than 8 minutes is about to expire on the server.
	function __takePreparedLogin(providerId, isLink){
		let found = null
		let logins = []
		for (let i = 0; i < root.__preparedLogins.length; i++){
			let login = root.__preparedLogins[i]
			let isFresh = Date.now() - login.preparedAt < 8 * 60 * 1000
			if (found === null && isFresh && login.providerId === providerId && login.isLink === isLink){
				found = login
			}
			else if (isFresh){
				logins.push(login)
			}
		}
		root.__preparedLogins = logins

		return found
	}

	function __queueLogin(providerId, isLink){
		if (!root.__isPrepareQueued(root.__prepareQueue, providerId, isLink)){
			let queue = root.__prepareQueue.slice()
			queue.push({ "providerId": providerId, "isLink": isLink })
			root.__prepareQueue = queue
		}
	}

	function __renewPreparedLogins(){
		let logins = root.__preparedLogins
		root.__preparedLogins = []
		for (let i = 0; i < logins.length; i++){
			root.__queueLogin(logins[i].providerId, logins[i].isLink)
		}

		root.__prepareNextExternalLogin()
	}

	function __clearPreparedLogins(){
		root.__preparedLogins = []
		root.__prepareQueue = []
	}

	function __beginExternalLogin(providerId, isLink){
		if (root.externalLoginInProgress){
			root.cancelExternalLogin()
		}

		root.externalLoginInProgress = true
		root.externalLoginProviderId = providerId
		root.__externalLoginIsLink = isLink

		let prepared = root.__takePreparedLogin(providerId, isLink)
		if (prepared !== null){
			root.__startExternalLogin(prepared.loginId, prepared.authorizationUrl)

			// A prepared login is single-use, the next attempt gets a new one.
			root.__queueLogin(providerId, isLink)
			root.__prepareNextExternalLogin()

			return
		}

		beginExternalLoginInput.m_providerId = providerId
		beginExternalLoginInput.m_productId = root.productId
		beginExternalLoginInput.m_link = isLink
		beginExternalLoginInput.m_systemUseNotificationAccepted = root.systemUseNotificationAccepted

		if (isLink){
			beginExternalLoginGqlSender.send(beginExternalLoginInput)
		}
		else{
			root.__sendWithoutAccessToken(beginExternalLoginGqlSender, beginExternalLoginInput)
		}
	}

	function __startExternalLogin(loginId, authorizationUrl){
		root.__externalLoginId = loginId
		root.__externalLoginDeadline = Date.now() + 10 * 60 * 1000
		externalLoginPollTimer.start()

		Qt.openUrlExternally(authorizationUrl)
	}

	function __failExternalLogin(message){
		let isLink = root.__externalLoginIsLink
		root.cancelExternalLogin()

		let errorText = (message && message !== "") ? message : qsTr("The sign-in could not be completed")
		root.externalLoginFailed(errorText)
		if (!isLink){
			root.loginFailed(errorText)
		}
	}

	function __pollExternalLogin(){
		if (root.__externalLoginId === ""){
			externalLoginPollTimer.stop()
			return
		}

		if (Date.now() > root.__externalLoginDeadline){
			root.__failExternalLogin(qsTr("The sign-in was not completed in time. Please try again."))
			return
		}

		if (completeExternalLoginGqlSender.state === "Loading"){
			return
		}

		completeExternalLoginInput.m_loginId = root.__externalLoginId
		if (root.__externalLoginIsLink){
			completeExternalLoginGqlSender.send(completeExternalLoginInput)
		}
		else{
			root.__sendWithoutAccessToken(completeExternalLoginGqlSender, completeExternalLoginInput)
		}
	}

	function __finishExternalLogin(status, message, authorization){
		if (status === "Pending"){
			return
		}

		// Every poll without the code would count as a failed attempt: the login waits for the code of the user
		if (status === "MfaRequired"){
			externalLoginPollTimer.stop()
			root.externalLoginMfaRequired(message ? message : "")
			return
		}

		if (status === "MfaSetupRequired"){
			root.__failExternalLogin(message ? message : qsTr("Set up two-factor authentication with the password sign-in first"))
			return
		}

		let providerId = root.externalLoginProviderId

		if (status === "SignedIn" && authorization){
			root.cancelExternalLogin()
			root.userTokenProvider.setLoginData(
						authorization.m_refreshToken,
						authorization.m_token,
						authorization.m_userId,
						authorization.m_username,
						authorization.m_systemId,
						root.normalizePermissions(authorization.m_permissions),
						authorization.m_isSuperuser)
			return
		}

		if (status === "Linked"){
			root.cancelExternalLogin()
			PopupManager.addSuccessMessage(qsTr("The account has been linked"), true)
			root.externalAccountLinked(providerId)
			return
		}

		root.__failExternalLogin(message)
	}

	// Finish an external login that waits for the second factor (externalLoginMfaRequired)
	function completeExternalLoginWithCode(code){
		if (root.__externalLoginId === "" || completeExternalLoginGqlSender.state === "Loading"){
			return
		}

		completeExternalLoginInput.m_loginId = root.__externalLoginId
		completeExternalLoginInput.m_mfaCode = code
		root.__sendWithoutAccessToken(completeExternalLoginGqlSender, completeExternalLoginInput)
		completeExternalLoginInput.m_mfaCode = ""
	}

	property Timer externalLoginPollTimer: Timer {
		interval: 2000
		repeat: true

		onTriggered: {
			root.__pollExternalLogin()
		}
	}

	property GqlSdlRequestSender systemUseNotificationGqlSender: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		gqlCommandId: ImtauthAuthorizationSdlCommandIds.s_getSystemUseNotification

		// Every answer ends the waiting, also a refused request that gets no onError()
		onFinished: {
			root.systemUseNotificationLoading = false
		}

		sdlObjectComp: Component {
			SystemUseNotification {
				onFinished: {
					root.systemUseNotificationText = m_enabled && m_text ? m_text : ""
					root.systemUseNotificationAcknowledgmentRequired = m_enabled && m_acknowledgmentRequired
					root.systemUseNotificationLoaded()
				}
			}
		}

		function createQueryParams(query){
		}

		function getHeaders(){
			return root.__emptyAuthTokenHeaders()
		}

		function onError(message, type){
			// Older servers know no notification. A failed read is shown as none too: the sign-in page reads it again
			// after a refused sign-in, and the server still refuses a sign-in it requires the acceptance for
			console.warn("Auth: the system use notification is not available:", message)
			// A failed read ends the waiting too, else the sign-in stays disabled
			root.systemUseNotificationLoading = false
			root.systemUseNotificationText = ""
			root.systemUseNotificationAcknowledgmentRequired = false
			root.systemUseNotificationLoaded()
		}
	}

	property GqlSdlRequestSender externalLoginProvidersGqlSender: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		gqlCommandId: ImtauthAuthorizationSdlCommandIds.s_getExternalLoginProviders

		sdlObjectComp: Component {
			ExternalLoginProviderList {
				onFinished: {
					let providers = []
					if (m_providers){
						for (let i = 0; i < m_providers.count; i++){
							let provider = m_providers.get(i).item
							if (provider){
								providers.push({
									"id": provider.m_id,
									"name": provider.m_name,
									"type": provider.m_providerType
								})
							}
						}
					}

					root.externalLoginProviders = providers
					root.externalLoginProvidersLoaded()

					if (!root.isLoggedIn()){
						root.__clearPreparedLogins()
						root.prepareExternalLogins(false)
					}
				}
			}
		}

		function createQueryParams(query){
		}

		function getHeaders(){
			return root.__emptyAuthTokenHeaders()
		}

		function onError(message, type){
			// Without the providers the page only offers the password sign-in.
			console.warn("Auth: external login providers are not available:", message)
			root.externalLoginProviders = []
		}
	}

	property BeginExternalLoginInput beginExternalLoginInput: BeginExternalLoginInput {}
	property GqlSdlRequestSender beginExternalLoginGqlSender: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		requestType: 1
		gqlCommandId: ImtauthAuthorizationSdlCommandIds.s_beginExternalLogin

		sdlObjectComp: Component {
			BeginExternalLoginPayload {
				onFinished: {
					if (m_loginId === "" || m_authorizationUrl === ""){
						root.__failExternalLogin(m_message)
						return
					}

					root.__startExternalLogin(m_loginId, m_authorizationUrl)
				}
			}
		}

		function getHeaders(){
			return root.__externalLoginIsLink ? {} : root.__emptyAuthTokenHeaders()
		}

		function onError(message, type){
			root.__failExternalLogin(message)
		}
	}

	property BeginExternalLoginInput prepareExternalLoginInput: BeginExternalLoginInput {}
	property GqlSdlRequestSender prepareExternalLoginGqlSender: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		requestType: 1
		gqlCommandId: ImtauthAuthorizationSdlCommandIds.s_beginExternalLogin

		sdlObjectComp: Component {
			BeginExternalLoginPayload {
				onFinished: {
					root.__storePreparedLogin(m_loginId, m_authorizationUrl)
				}
			}
		}

		function getHeaders(){
			let isLink = root.__preparingProvider ? root.__preparingProvider.isLink : false
			return isLink ? {} : root.__emptyAuthTokenHeaders()
		}

		function onError(message, type){
			// Without a prepared login the click starts the login itself.
			console.warn("Auth: external login could not be prepared:", message)
			root.__storePreparedLogin("", "")
		}
	}

	// A prepared login expires on the server after 10 minutes.
	property Timer preparedLoginsRefreshTimer: Timer {
		interval: 5 * 60 * 1000
		repeat: true
		running: root.__preparedLogins.length > 0

		onTriggered: root.__renewPreparedLogins()
	}

	property ExternalLoginInput completeExternalLoginInput: ExternalLoginInput {}
	property GqlSdlRequestSender completeExternalLoginGqlSender: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		requestType: 1
		gqlCommandId: ImtauthAuthorizationSdlCommandIds.s_completeExternalLogin

		sdlObjectComp: Component {
			ExternalLoginPayload {
				onFinished: {
					root.__finishExternalLogin(m_status, m_message, m_authorization)
				}
			}
		}

		function getHeaders(){
			return root.__externalLoginIsLink ? {} : root.__emptyAuthTokenHeaders()
		}

		function onError(message, type){
			// A failed poll is retried by the timer until the login expires.
			console.warn("Auth: external login poll failed:", message)
		}
	}
}
