// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtguigql 1.0
import imtauthgui 1.0
import imtauthProfileSdl 1.0
import imtauthTenantMembershipsSdl 1.0
import imtauthPersonalAccessTokensSdl 1.0
import imtauthAuthorizationSdl 1.0
import imtbaseImtCollectionSdl 1.0

/**
 * GqlBasedProfileApiClient
 *
 * GQL/SDL implementation of the ProfileApiClient contract (must mirror
 * ProfileApiClient.qml's signals/properties — this does NOT instantiate that
 * type; see GqlBasedTenantManagementApiClient for the same convention).
 * This is the ONLY place (on the Profile side) that imports the Profile /
 * TenantMemberships / PersonalAccessTokens SDL modules and owns the
 * GqlSdlRequestSender / GqlBasedPermissionsProvider instances.
 *
 * The orchestrator (ProfileView) and its pages depend only on the abstract
 * contract; the embedding view (UserPanel) injects this concrete client.
 *
 * userId / productId are read from the AuthorizationController singleton
 * internally, so callers never pass identity around.
 */
QtObject {
	id: root

	property string permissionPath: ""

	// Password policy for the profile's password section (imtauthgui owns no GQL).
	property GqlBasedPasswordPolicyProvider passwordPolicy: GqlBasedPasswordPolicyProvider {
		permissionPath: root.permissionPath
	}

	readonly property string __userId: AuthorizationController.userTokenProvider.userId
	readonly property string __productId: AuthorizationController.productId

	// Managed imperatively (set/cleared inside getProfile()/setProfile() and their
	// onFinished handlers below) instead of a reactive binding against the request
	// senders' .state — avoids depending on declaration order between this
	// property and the senders it would otherwise reference.
	property bool loading: false

	property GqlBasedPermissionsProvider __permissionsProvider: GqlBasedPermissionsProvider {
		productId: root.__productId
	}

	property var permissionsProvider: __permissionsProvider

	// =========================================================================
	// Abstract contract (must mirror ProfileApiClient.qml)
	// =========================================================================

	property var lastProfile: null
	signal profileReceived(var profile)
	signal profileSaved()
	signal emailConfirmationRequired()
	signal emailChangeConfirmed()
	// The code was wrong or has expired
	signal emailChangeRefused(string message)

	signal organizationsReceived(var organizations)
	signal organizationsReceiveFailed(string message)

	signal invitationAccepted()
	signal invitationRejected()

	signal tokenListReceived(var tokens)
	signal tokenCreated(string token)
	signal tokenDeleted(string message)
	signal tokenRevoked(string message)

	signal linkedAccountsReceived(var accounts, bool hasPassword)
	signal accountUnlinked(string providerId)
	signal linkedAccountOperationFailed(string message)

	signal profileOperationFailed(string message)
	signal organizationOperationFailed(string message)
	signal tokenOperationFailed(string message)

	// =========================================================================
	// Profile
	// =========================================================================

	property GqlSdlRequestSender getProfileRequest: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		gqlCommandId: ImtauthProfileSdlCommandIds.s_getProfile
		sdlObjectComp: Component {
			ProfileData {
				onFinished: {
					root.loading = false
					root.lastProfile = this
					root.profileReceived(this)
				}
			}
		}
		inputObjectComp: Component {
			GetProfileInput {
				m_id: root.__userId
				m_productId: root.__productId
			}
		}
		function onError(message, type) {
			root.loading = false
			root.profileOperationFailed(message)
		}
	}

	property SetProfileInput __setProfileInput: SetProfileInput {}
	property GqlSdlRequestSender setProfileRequest: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		gqlCommandId: ImtauthProfileSdlCommandIds.s_setProfile
		sdlObjectComp: Component {
			SetProfileResponse {
				onFinished: {
					root.loading = false
					root.profileSaved()
					if (m_emailConfirmationRequired) {
						root.emailConfirmationRequired()
					}
				}
			}
		}
		function onError(message, type) {
			root.loading = false
			root.profileOperationFailed(message)
		}
	}

	property ConfirmEmailChangeInput __confirmEmailChangeInput: ConfirmEmailChangeInput {}
	property GqlSdlRequestSender __confirmEmailChangeRequest: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		requestType: 1
		gqlCommandId: ImtauthProfileSdlCommandIds.s_confirmEmailChange
		sdlObjectComp: Component {
			ConfirmEmailChangePayload {
				onFinished: {
					root.loading = false
					if (m_success) {
						root.emailChangeConfirmed()
						root.getProfile()
					} else {
						root.emailChangeRefused(m_message)
					}
				}
			}
		}
		function onError(message, type) {
			root.loading = false
			root.profileOperationFailed(message)
		}
	}

	function confirmEmailChange(id, code) {
		root.__confirmEmailChangeInput.m_id = id || ""
		root.__confirmEmailChangeInput.m_code = code || ""
		root.loading = true
		root.__confirmEmailChangeRequest.send(root.__confirmEmailChangeInput)
	}

	function getProfile() {
		root.loading = true
		getProfileRequest.send()
	}

	function setProfile(id, name, email) {
		root.__setProfileInput.m_id = id || ""
		root.__setProfileInput.m_name = name || ""
		root.__setProfileInput.m_email = email || ""
		root.loading = true
		setProfileRequest.send(root.__setProfileInput)
	}

	// =========================================================================
	// Invitations
	// =========================================================================

	property AcceptTenantInvitationInput __acceptInvitationInput: AcceptTenantInvitationInput {}
	property GqlSdlRequestSender __acceptInvitationSender: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		requestType: 1
		gqlCommandId: ImtauthTenantMembershipsSdlCommandIds.s_acceptTenantInvitation
		sdlObjectComp: Component {
			AcceptTenantInvitationPayload {
				onFinished: {
					if (m_success) {
						AuthorizationController.tenantInvitationAccepted("", "")
						root.invitationAccepted()
					} else if (m_errorMessage && m_errorMessage !== "") {
						root.organizationOperationFailed(m_errorMessage)
					}
				}
			}
		}
		function onError(message, type) {
			root.organizationOperationFailed(message)
		}
	}

	// =========================================================================
	// Organizations
	// =========================================================================

	property GqlSdlRequestSender __getOrganizationsRequest: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		gqlCommandId: ImtauthProfileSdlCommandIds.s_getUserOrganizations
		sdlObjectComp: Component {
			GetUserOrganizationsPayload {
				onFinished: {
					let list = []
					let organizations = m_organizations
					if (organizations) {
						for (let i = 0; i < organizations.count; i++) {
							let organization = organizations.get(i).item
							if (organization && organization.m_isActive) {
								list.push({
									id: String(organization.m_id || ""),
									name: String(organization.m_name || organization.m_id || ""),
									role: String(organization.m_role || ""),
									isDelegated: organization.m_isDelegated === true,
									icon: String(organization.m_icon || "")
								})
							}
						}
					}

					root.organizationsReceived(list)
				}
			}
		}
		inputObjectComp: Component {
			GetUserOrganizationsInput {
				m_id: root.__userId
				m_productId: root.__productId
			}
		}
		function onError(message, type) {
			root.organizationsReceiveFailed(message)
		}
	}

	function getOrganizations() {
		root.__getOrganizationsRequest.send()
	}

	property RejectTenantInvitationInput __rejectInvitationInput: RejectTenantInvitationInput {}
	property GqlSdlRequestSender __rejectInvitationSender: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		requestType: 1
		gqlCommandId: ImtauthTenantMembershipsSdlCommandIds.s_rejectTenantInvitation
		sdlObjectComp: Component {
			RejectTenantInvitationPayload {
				onFinished: {
					if (m_success) {
						AuthorizationController.tenantInvitationRejected("", "")
						root.invitationRejected()
					} else if (m_errorMessage && m_errorMessage !== "") {
						root.organizationOperationFailed(m_errorMessage)
					}
				}
			}
		}
		function onError(message, type) {
			root.organizationOperationFailed(message)
		}
	}

	function acceptInvitation(invitationId) {
		root.__acceptInvitationInput.m_invitationId = invitationId || ""
		root.__acceptInvitationSender.send(root.__acceptInvitationInput)
	}

	function rejectInvitation(invitationId) {
		root.__rejectInvitationInput.m_invitationId = invitationId || ""
		root.__rejectInvitationSender.send(root.__rejectInvitationInput)
	}

	// =========================================================================
	// Personal Access Tokens
	// =========================================================================

	property CreateTokenInput __createTokenInput: CreateTokenInput {}
	property InputId __inputId: InputId {}
	property UserIdInput __userIdInput: UserIdInput {}

	property GqlSdlRequestSender __getTokenListRequest: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		gqlCommandId: ImtauthPersonalAccessTokensSdlCommandIds.s_getTokenList
		sdlObjectComp: Component {
			PersonalAccessTokenList {
				onFinished: {
					root.tokenListReceived(this)
				}
			}
		}

		function onError(message, type) {
			root.tokenOperationFailed(message)
		}
	}

	property GqlSdlRequestSender __createTokenRequest: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		gqlCommandId: ImtauthPersonalAccessTokensSdlCommandIds.s_createToken
		requestType: 1
		sdlObjectComp: Component {
			CreateTokenPayload {
				onFinished: {
					if (m_success) {
						root.tokenCreated(m_token)
						root.getTokenList()
					} else {
						root.tokenOperationFailed(m_message)
					}
				}
			}
		}

		function onError(message, type) {
			root.tokenOperationFailed(message)
		}
	}

	property GqlSdlRequestSender __deleteTokenRequest: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		gqlCommandId: ImtauthPersonalAccessTokensSdlCommandIds.s_deleteToken
		requestType: 1
		sdlObjectComp: Component {
			DeleteTokenPayload {
				onFinished: {
					if (m_success) {
						root.tokenDeleted(m_message)
						root.getTokenList()
					} else {
						root.tokenOperationFailed(m_message)
					}
				}
			}
		}

		function onError(message, type) {
			root.tokenOperationFailed(message)
		}
	}

	property GqlSdlRequestSender __revokeTokenRequest: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		gqlCommandId: ImtauthPersonalAccessTokensSdlCommandIds.s_revokeToken
		requestType: 1
		sdlObjectComp: Component {
			RevokeTokenPayload {
				onFinished: {
					if (m_success) {
						root.tokenRevoked(m_message)
						root.getTokenList()
					} else {
						root.tokenOperationFailed(m_message)
					}
				}
			}
		}

		function onError(message, type) {
			root.tokenOperationFailed(message)
		}
	}

	function getTokenList() {
		root.__userIdInput.m_userId = root.__userId
		root.__getTokenListRequest.send(root.__userIdInput)
	}

	function createToken(name, description, scopes, expiresAt) {
		root.__createTokenInput.m_userId = root.__userId
		root.__createTokenInput.m_productId = root.__productId
		root.__createTokenInput.m_name = name
		root.__createTokenInput.m_description = description
		root.__createTokenInput.m_scopes = scopes
		root.__createTokenInput.m_expiresAt = expiresAt
		root.__createTokenRequest.send(root.__createTokenInput)
	}

	function deleteToken(tokenId) {
		root.__inputId.m_id = tokenId
		root.__deleteTokenRequest.send(root.__inputId)
	}

	function revokeToken(tokenId) {
		root.__inputId.m_id = tokenId
		root.__revokeTokenRequest.send(root.__inputId)
	}

	// =========================================================================
	// Linked external accounts
	// =========================================================================

	property GqlSdlRequestSender __getLinkedAccountsRequest: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		gqlCommandId: ImtauthAuthorizationSdlCommandIds.s_getExternalIdentities
		sdlObjectComp: Component {
			ExternalIdentityList {
				onFinished: {
					let accounts = []
					if (m_identities) {
						for (let i = 0; i < m_identities.count; i++) {
							let identity = m_identities.get(i).item
							if (identity) {
								accounts.push({
									"providerId": identity.m_providerId,
									"providerName": identity.m_providerName,
									"providerType": identity.m_providerType,
									"email": identity.m_email,
									"linkedAt": identity.m_linkedAt,
									"lastSignInAt": identity.m_lastSignInAt
								})
							}
						}
					}

					root.linkedAccountsReceived(accounts, m_hasPassword === true)
				}
			}
		}

		function createQueryParams(query) {
		}

		function onError(message, type) {
			root.linkedAccountOperationFailed(message)
		}
	}

	property UnlinkExternalIdentityInput __unlinkAccountInput: UnlinkExternalIdentityInput {}
	property GqlSdlRequestSender __unlinkAccountRequest: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		gqlCommandId: ImtauthAuthorizationSdlCommandIds.s_unlinkExternalIdentity
		requestType: 1
		sdlObjectComp: Component {
			UnlinkExternalIdentityPayload {
				onFinished: {
					if (m_ok) {
						root.accountUnlinked(root.__unlinkAccountInput.m_providerId)
						root.getLinkedAccounts()
					} else {
						root.linkedAccountOperationFailed(m_message)
					}
				}
			}
		}

		function onError(message, type) {
			root.linkedAccountOperationFailed(message)
		}
	}

	function getLinkedAccounts() {
		root.__getLinkedAccountsRequest.send()
	}

	function unlinkAccount(providerId) {
		root.__unlinkAccountInput.m_providerId = providerId
		root.__unlinkAccountRequest.send(root.__unlinkAccountInput)
	}
}
