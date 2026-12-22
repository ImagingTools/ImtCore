// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtauthgui 1.0

/**
 * PersonalSpaceDialog
 *
 * The settings of the personal space, the counterpart of the editor of an organization: the relations of the user
 * with organizations, on the same pages as the organization sees them from its side.
 * - Partners: the organizations the user is connected to, and the documents shared in the personal space.
 * - Contracts: the contracts of the user from every organization, and the contracts the user proposed.
 * It is opened only in the personal space; a switch to an organization closes it.
 */
Dialog {
	id: dialog

	objectName: "PersonalSpaceDialog"

	width: ModalDialogManager.activeView ? ModalDialogManager.activeView.width - 2 * Style.marginXL : Style.sizeHintXXXL
	height: ModalDialogManager.activeView ? ModalDialogManager.activeView.height - 2 * Style.marginXL : Style.sizeHintXXL
	title: qsTr("Personal space")
	canMove: false
	backgroundColor: Style.baseColor

	// Transports, given by the one who opens the dialog
	property var contractsApiClient: null
	property var connectionsApiClient: null
	property var proposalsApiClient: null

	// The page shown first, e.g. "Contracts"; the first page when empty
	property string initialPageId: ""
	// The contract of a notification, opened on the page Contracts
	property string contractToOpenId: ""

	// The counts of what waits for the answer of the user, as the dialog reads them: the badges of the one who opened it follow
	signal contractsCountRead(int count)
	signal invitationsCountRead(int count)

	// A switch to an organization ends the personal space
	Connections {
		target: AuthorizationController

		function onTenantSelected(tenantId) {
			if (tenantId !== "")
				dialog.finished(Enums.cancel)
		}
	}

	contentComp: Component {
		Item {
			id: content

			width: dialog.width
			height: dialog.height - Style.controlHeightL

			// The badges count again when a contract or an organization asks the user. The contracts of the user come
			// from every organization, whose subscriptions do not reach the personal space: its own notification tells
			// the open list and card of the contract to read again
			function onNotificationsReceived(items) {
				for (var i = 0; i < items.length; i++) {
					if (items[i].subjectTypeId === "UserContract") {
						if (dialog.contractsApiClient)
							dialog.contractsApiClient.contractNotified(items[i].subjectId || "", "", "", "")
						Qt.callLater(content.readContractsBadge)
					}
					else if (items[i].subjectTypeId === "MyConnection")
						Qt.callLater(content.readInvitationsBadge)
				}
			}

			Component.onCompleted: Events.subscribeEvent("NotificationsReceived", content.onNotificationsReceived)
			Component.onDestruction: Events.unSubscribeEvent("NotificationsReceived", content.onNotificationsReceived)

			MultiPageView {
				id: multiPageView
				objectName: "personalSpacePages"

				anchors.fill: parent
				panelWidth: Style.sizeHintXXS

				// The dialog gets its transports after its content is built: the pages are made once they are there
				Component.onCompleted: Qt.callLater(content.buildPages)
			}

			// The same groups as in the editor of an organization; a page without its transport is not offered
			function buildPages() {
				multiPageView.clear()
				multiPageView.addPage("PartnersGroup", qsTr("Partners"), null, "Icons/Participant")
				if (dialog.connectionsApiClient)
					multiPageView.addSubPage("PartnersGroup", "Organizations", qsTr("Organizations"), connectionsPageComp)
				if (ApplicationInfoProvider.documentSharingEnabled)
					multiPageView.addSubPage("PartnersGroup", "DocumentShares", qsTr("Shared documents"), documentSharesPageComp)
				multiPageView.toggleExpanded("PartnersGroup")

				multiPageView.addPage("ContractsGroup", qsTr("Contracts"), null, "Icons/Assignment")
				if (dialog.contractsApiClient)
					multiPageView.addSubPage("ContractsGroup", "Contracts", qsTr("All contracts"), contractsPageComp)
				if (dialog.proposalsApiClient)
					multiPageView.addSubPage("ContractsGroup", "ContractProposals", qsTr("My proposals"), proposalsPageComp)
				multiPageView.toggleExpanded("ContractsGroup")

				content.readContractsBadge()
				content.readInvitationsBadge()
				multiPageView.currentIndex = 0
				content.showInitialPage()
			}

			// A dialog gets its parameters after its content is built: the pages and the page asked for follow them
			Connections {
				target: dialog

				function onContractsApiClientChanged() {
					Qt.callLater(content.buildPages)
				}

				function onConnectionsApiClientChanged() {
					Qt.callLater(content.buildPages)
				}

				function onProposalsApiClientChanged() {
					Qt.callLater(content.buildPages)
				}

				function onInitialPageIdChanged() {
					content.showInitialPage()
				}

				function onContractToOpenIdChanged() {
					content.showInitialPage()
				}
			}

			function showInitialPage() {
				var pageId = dialog.contractToOpenId !== "" ? "Contracts" : dialog.initialPageId
				var index = pageId !== "" ? multiPageView.getIndexById(pageId) : -1
				if (index >= 0)
					multiPageView.activatePage(index)
			}

			property int __contractsBadgeRequest: 0
			property int __connectionsBadgeRequest: 0

			// What waits for the answer of the user, the counts only
			function readContractsBadge() {
				if (dialog.contractsApiClient && multiPageView.getIndexById("Contracts") >= 0) {
					var contractsNumber = ++content.__contractsBadgeRequest
					dialog.contractsApiClient.fetchMyContracts({"count": 0}, function(data, errorText) {
						if (!data || !content || contractsNumber !== content.__contractsBadgeRequest)
							return
						content.showContractsCount(data.unansweredCount)
					})
				}
			}

			function readInvitationsBadge() {
				if (dialog.connectionsApiClient && multiPageView.getIndexById("Organizations") >= 0) {
					var connectionsNumber = ++content.__connectionsBadgeRequest
					dialog.connectionsApiClient.fetchMyConnectionRequests({"count": 0, "toAnswerOnly": true}, function(data, errorText) {
						if (!data || !content || connectionsNumber !== content.__connectionsBadgeRequest)
							return
						multiPageView.setPageBadge("Organizations", data.totalCount > 0 ? String(data.totalCount) : "")
						dialog.invitationsCountRead(data.totalCount)
					})
				}
			}

			function showContractsCount(count) {
				multiPageView.setPageBadge("Contracts", count > 0 ? String(count) : "")
				dialog.contractsCountRead(count)
			}

			Component {
				id: connectionsPageComp

				UserConnectionsPage {
					side: "User"
					title: qsTr("Organizations")
					apiClient: dialog.connectionsApiClient
					proposalsApiClient: dialog.proposalsApiClient

					onCommandSucceeded: content.readInvitationsBadge()
				}
			}

			Component {
				id: documentSharesPageComp

				TenantDocumentSharesPage {
					isPersonal: true
					title: qsTr("Shared documents")
				}
			}

			Component {
				id: contractsPageComp

				TenantContractsPage {
					side: "User"
					contractsApiClient: dialog.contractsApiClient
					contractToOpenId: dialog.contractToOpenId

					onContractOpenHandled: dialog.contractToOpenId = ""
					onUnansweredCountRead: content.showContractsCount(count)
				}
			}

			Component {
				id: proposalsPageComp

				ContractProposalsPage {
					side: "User"
					title: qsTr("My proposals")
					apiClient: dialog.proposalsApiClient
				}
			}
		}
	}
}
