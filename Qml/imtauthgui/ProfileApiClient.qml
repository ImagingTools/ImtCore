// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0

/**
 * ProfileApiClient
 *
 * Abstract contract (interface) for the user Profile operations:
 *   - profile data (load / save)
 *   - organizations (list / switch is done via AuthorizationController)
 *   - tenant invitations (accept / reject) and leaving an organization
 *   - Personal Access Tokens (list / create / delete / revoke)
 *
 * The ProfileView orchestrator and its pages depend on this contract — NOT on any
 * concrete transport (GQL/SDL). A concrete implementation (e.g. GqlBasedProfileApiClient)
 * provides the actual transport.
 *
 * This file MUST NOT import imtguigql or any SDL module.
 */
QtObject {
	id: root

	// True while any request is in flight (drives the ProfileView loading overlay).
	property bool loading: false

	// Provider used by the "New Token" dialog to populate the scopes tree.
	// A concrete implementation exposes a PermissionsProvider-compatible object.
	property var permissionsProvider: null

	// Policy used by the password section to check a candidate before sending it.
	// A concrete implementation exposes a PasswordPolicyController-compatible object.
	property var passwordPolicy: null

	// --- Profile ---
	// Cached result of the last successful getProfile() call, so a page that
	// mounts (or re-mounts) after the fetch already completed can read the
	// current value immediately instead of waiting for another round-trip.
	property var lastProfile: null
	signal profileReceived(var profile)
	signal profileSaved()
	// A new e-mail is set only after the code sent to it is confirmed
	signal emailConfirmationRequired()
	signal emailChangeConfirmed()
	// The code was wrong or has expired
	signal emailChangeRefused(string message)

	// --- Organizations ---
	// organizations: plain JS array of { id, name, role, isDelegated, icon } of the active organizations of the user;
	// role is the relation the server names in English: Owner, Creator or Member;
	// icon is a round PNG image as base64, empty without an icon
	signal organizationsReceived(var organizations)
	signal organizationsReceiveFailed(string message)

	// --- Invitations ---
	signal invitationAccepted()
	signal invitationRejected()

	// --- Personal Access Tokens ---
	// tokens: the PersonalAccessTokenList model (opaque to pages, used as table elements)
	signal tokenListReceived(var tokens)
	signal tokenCreated(string token)
	signal tokenDeleted(string message)
	signal tokenRevoked(string message)

	// --- Linked external accounts (Google, Apple, Facebook) ---
	// accounts: plain JS array of { providerId, providerName, providerType, email, linkedAt, lastSignInAt }
	// hasPassword: false if the linked accounts are the user's only way to sign in
	signal linkedAccountsReceived(var accounts, bool hasPassword)
	signal accountUnlinked(string providerId)
	signal linkedAccountOperationFailed(string message)

	// --- Errors, scoped by concern so each page can listen only to what's
	// relevant to its own actions (a token-page error must never surface a
	// banner on the General page, and vice versa). Invitation errors go to the account menu. ---
	signal profileOperationFailed(string message)
	signal organizationOperationFailed(string message)
	signal tokenOperationFailed(string message)

	// --- Stub methods (overridden by concrete implementations) ---
	function getProfile() {}
	function setProfile(id, name, email) {}
	function confirmEmailChange(id, code) {}

	function getOrganizations() {}

	function acceptInvitation(invitationId) {}
	function rejectInvitation(invitationId) {}

	function getTokenList() {}
	function createToken(name, description, scopes, expiresAt) {}
	function deleteToken(tokenId) {}
	function revokeToken(tokenId) {}

	// Linking itself starts a sign-in with the provider: AuthorizationController.linkExternalAccount()
	function getLinkedAccounts() {}
	function unlinkAccount(providerId) {}
}
