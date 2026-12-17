// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.15
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtguigql 1.0
import imtauthgui 1.0

/**
 * ProfileView
 *
 * Thin orchestrator for the user Profile. Composes a MultiPageView over the
 * profile pages (General / Contracts / Organizations / Access Tokens / Roles & Permissions)
 * above an identity banner. It kicks off the initial profile
 * fetch and relays cross-cutting concerns (loading, errors, reload triggers) —
 * each page owns and reads its own slice of data directly from `apiClient`
 * rather than having it forwarded down through this container.
 *
 * The view itself does NOT depend on any concrete transport (no GQL/SDL imports).
 * The concrete client (GqlBasedProfileApiClient) is injected by the embedding view
 * (UserPanel) via `apiClient`, mirroring the TenantEditor + apiClient pattern.
 */
ViewBase {
	id: container

	commandsPanelVisible: false
	contentColor: Style.baseColor

	/**
	 * Injected transport implementing the ProfileApiClient contract.
	 * Must be set by the embedding view before the view becomes active.
	 */
	property var apiClient: null

	// The contracts of the user (ContractsApiClient); the view makes its own when none is given
	property var contractsApiClient: null
	// The organizations of the user (UserConnectionsApiClient); the view makes its own when none is given
	property var connectionsApiClient: null
	// The contracts the user proposes (ContractProposalsApiClient); the view makes its own when none is given
	property var proposalsApiClient: null
	// The page shown first, e.g. "Contracts"; the first page when empty
	property string initialPageId: ""

	// A dialog gets its parameters after its content is built: the page asked for later is shown then
	onInitialPageIdChanged: container.__showInitialPage()

	function __showInitialPage() {
		var index = container.initialPageId !== "" ? multiPageView.getIndexById(container.initialPageId) : -1
		if (index >= 0)
			multiPageView.currentIndex = index
	}

	// Only used to paint the identity banner (avatar + name); each page
	// independently subscribes to the same apiClient signal for its own data.
	property var __headerProfile: null

	// Guards the open-time fetch: Component.onCompleted and onApiClientChanged
	// both fire when apiClient is injected via binding (UserPanel -> Dialog ->
	// ProfileView). Without this flag each open issued GetProfile twice.
	property bool __initialLoadDone: false

	readonly property string __displayName: container.__headerProfile
		? (container.__headerProfile.m_name || container.__headerProfile.m_username || "")
		: ""

	function __initialsOf(text) {
		return Functions.initialsOf(text)
	}

	Component.onCompleted: {
		if (!container.contractsApiClient)
			container.contractsApiClient = gqlContractsApiClientComp.createObject(container)
		if (!container.connectionsApiClient)
			container.connectionsApiClient = gqlConnectionsApiClientComp.createObject(container)
		if (!container.proposalsApiClient)
			container.proposalsApiClient = gqlProposalsApiClientComp.createObject(container)
		container.__ensureInitialLoad()
		container.__readUnansweredCount()
		container.__readPendingConnectionCount()
	}

	// The badge of the contracts: the count only, the list is read when the page is shown
	function __readUnansweredCount() {
		if (!container.contractsApiClient)
			return
		container.contractsApiClient.fetchMyContracts({"count": 0}, function(data, errorText) {
			if (container && data)
				container.setUnansweredCount(data.unansweredCount)
		})
	}

	function setUnansweredCount(count) {
		multiPageView.setPageBadge("Contracts", count > 0 ? String(count) : "")
	}

	// The badge of the organizations: the invitations waiting for the answer of the user, the count only;
	// the requests the user sent wait for the organizations
	function __readPendingConnectionCount() {
		if (!container.connectionsApiClient)
			return
		container.connectionsApiClient.fetchMyConnectionRequests({"count": 0, "toAnswerOnly": true}, function(data, errorText) {
			if (container && data)
				container.setPendingConnectionCount(data.totalCount)
		})
	}

	function setPendingConnectionCount(count) {
		multiPageView.setPageBadge("Organizations", count > 0 ? String(count) : "")
	}

	// apiClient is injected via a property binding (UserPanel -> Dialog.contentComp
	// -> ProfileView), several Loader layers deep. If that binding hasn't settled
	// by the time Component.onCompleted runs, the initial fetch would never
	// happen — so also react the moment apiClient actually becomes available.
	// __ensureInitialLoad() is idempotent so the onCompleted + changed race
	// only issues one pair of requests.
	onApiClientChanged: {
		if (!container.apiClient) {
			container.__initialLoadDone = false
			container.__headerProfile = null
			return
		}
		container.__ensureInitialLoad()
	}

	function __ensureInitialLoad() {
		if (!container.apiClient)
			return
		if (container.__initialLoadDone)
			return
		container.__initialLoadDone = true
		container.__headerProfile = container.apiClient.lastProfile
		container.__reload()
	}

	function __reload() {
		if (!container.apiClient)
			return
		container.apiClient.getProfile()
	}

	// Membership notifications update the profile only while it is shown; a hidden one reloads when shown.
	property bool __reloadPending: false

	function __reloadWhenVisible() {
		if (container.visible)
			container.__reload()
		else
			container.__reloadPending = true
	}

	onVisibleChanged: {
		if (container.visible && container.__reloadPending) {
			container.__reloadPending = false
			container.__reload()
		}
	}

	Connections {
		target: container.apiClient ? container.apiClient : null

		// Besides updating the banner, explicitly push the freshly received data
		// into any already-loaded pages. Each page also listens to the apiClient
		// directly, but pushing it here too removes any dependency on exactly one
		// propagation path succeeding — in particular it fixes the case where the
		// very first fetch after opening the dialog resolves before that
		// redundancy would otherwise matter.
		function onProfileReceived(profile) {
			container.__headerProfile = profile
			var generalPage = multiPageView.getPageById("General")
			if (generalPage && generalPage.applyProfile)
				generalPage.applyProfile(profile)
			var accessPage = multiPageView.getPageById("Access")
			if (accessPage && accessPage.applyProfile)
				accessPage.applyProfile(profile)
		}
		function onProfileSaved() {
			// Refresh from the server's confirmed state — this is the only point
			// where the banner (and General page) should pick up the new name /
			// email, not while the user is still typing. The "Profile saved"
			// notification itself is shown locally by ProfileGeneralPage.
			container.apiClient.getProfile()
		}
		// profileOperationFailed / tokenOperationFailed are shown as in-dialog banners
		// local to the page that triggered them (General / Access Tokens), not here.
	}

	// Refresh when the active tenant / membership state changes (same triggers as
	// the previous inline implementation).
	Connections {
		target: AuthorizationController

		function onTenantSelected(tenantId) { container.__reload() }
		function onTenantInvitationAccepted(tenantId, membershipId) { container.__reloadWhenVisible() }
		function onTenantInvitationRejected(tenantId, membershipId) { container.__reloadWhenVisible() }
		function onTenantOwnershipTransferred(tenantId) { container.__reloadWhenVisible() }
		function onTenantMembershipRoleChanged(tenantId, userId, role) { container.__reloadWhenVisible() }
		function onTenantMembershipRemoved(tenantId, userId) { container.__reloadWhenVisible() }
		function onMembershipNotificationsResumed() { container.__reloadWhenVisible() }
	}

	// --- Identity banner ---
	Item {
		id: identityBanner
		anchors.top: parent.top
		anchors.left: parent.left
		anchors.right: parent.right
		height: avatarRow.height + 2 * Style.marginL

		Row {
			id: avatarRow
			anchors.left: parent.left
			anchors.verticalCenter: parent.verticalCenter
			anchors.leftMargin: Style.marginXL
			spacing: Style.marginM

			Rectangle {
				width: 44
				height: 44
				radius: width / 2
				color: Style.imagingToolsAccentColor
				anchors.verticalCenter: parent.verticalCenter

				Text {
					anchors.centerIn: parent
					text: container.__initialsOf(container.__displayName)
					color: Style.baseColor
					font.family: Style.fontFamilyBold
					font.pixelSize: Style.fontSizeM
					font.bold: true
				}
			}

			Column {
				anchors.verticalCenter: parent.verticalCenter
				spacing: 2

				Text {
					text: container.__displayName !== "" ? container.__displayName : qsTr("My Account")
					color: Style.textColor
					font.family: Style.fontFamilyBold
					font.pixelSize: Style.fontSizeL
					font.bold: true
					elide: Text.ElideRight
				}

				Text {
					visible: container.__headerProfile ? container.__headerProfile.m_email !== "" : false
					text: container.__headerProfile ? container.__headerProfile.m_email : ""
					color: Style.inactiveTextColor
					font.family: Style.fontFamily
					font.pixelSize: Style.fontSizeS
				}
			}
		}
	}

	Rectangle {
		id: bannerSeparator
		anchors.top: identityBanner.bottom
		anchors.left: parent.left
		anchors.right: parent.right
		height: 1
		color: Style.borderColor
	}

	MultiPageView {
		id: multiPageView
		objectName: "profilePages"
		anchors.top: bannerSeparator.bottom
		anchors.left: parent.left
		anchors.right: parent.right
		anchors.bottom: parent.bottom
		panelWidth: Style.sizeHintXXS

		Component.onCompleted: {
			multiPageView.addPage("General", qsTr("General"), generalPageComp, "Icons/Settings")
			multiPageView.addPage("Contracts", qsTr("Contracts"), contractsPageComp, "Icons/Assignment")
			multiPageView.addPage("Organizations", qsTr("Organizations"), connectionsPageComp, "Icons/Organization")
			multiPageView.addPage("Proposals", qsTr("Proposals"), proposalsPageComp, "Icons/Edit")
			multiPageView.addPage("AccessTokens", qsTr("Access Tokens"), tokensPageComp, "Icons/Key")
			multiPageView.addPage("Access", qsTr("Roles & Permissions"), accessPageComp, "Icons/Role")
			container.__addLinkedAccountsPage()
			multiPageView.currentIndex = 0
			container.__showInitialPage()

			AuthorizationController.loadExternalLoginProviders()
		}
	}

	// The tab exists only when the server offers sign-in providers.
	function __addLinkedAccountsPage() {
		if (AuthorizationController.externalLoginProviders.length === 0)
			return
		if (multiPageView.getIndexById("LinkedAccounts") >= 0)
			return
		multiPageView.addPage("LinkedAccounts", qsTr("Linked Accounts"), linkedAccountsPageComp, "Icons/Link")
	}

	Connections {
		target: AuthorizationController

		function onExternalLoginProvidersLoaded() {
			container.__addLinkedAccountsPage()
		}
	}

	Component {
		id: linkedAccountsPageComp
		ProfileLinkedAccountsPage {
			apiClient: container.apiClient
		}
	}

	Component {
		id: generalPageComp
		ProfileGeneralPage {
			apiClient: container.apiClient
		}
	}

	Component {
		id: contractsPageComp
		ProfileContractsPage {
			id: profileContractsPage
			apiClient: container.contractsApiClient
			onUnansweredCountRead: container.setUnansweredCount(count)
		}
	}

	Component {
		id: gqlContractsApiClientComp
		GqlBasedContractsApiClient {}
	}

	Component {
		id: connectionsPageComp
		ProfileConnectionsPage {
			apiClient: container.connectionsApiClient
			proposalsApiClient: container.proposalsApiClient
			onPendingCountRead: container.__readPendingConnectionCount()
		}
	}

	Component {
		id: proposalsPageComp
		ProfileContractProposalsPage {
			apiClient: container.proposalsApiClient
		}
	}

	Component {
		id: gqlProposalsApiClientComp
		GqlBasedContractProposalsApiClient {}
	}

	Component {
		id: gqlConnectionsApiClientComp
		GqlBasedUserConnectionsApiClient {}
	}

	Component {
		id: tokensPageComp
		ProfileTokensPage {
			apiClient: container.apiClient
		}
	}

	Component {
		id: accessPageComp
		ProfileAccessPage {
			apiClient: container.apiClient
		}
	}

	Loading {
		id: loading
		anchors.fill: parent
		visible: container.apiClient ? container.apiClient.loading : false
		background.color: Style.baseColor
	}
}
