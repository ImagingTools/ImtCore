// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtauthgui 1.0

/**
 * TenantPartnerCard
 *
 * The card of a row of the address book, opened in place of the list: the tab Summary says how the organization is
 * connected with the partner, the tab Contracts lists the contracts with it (the contracts page with the partner as its
 * counterparty). A connected partner can be removed from the address book; its contracts stay in force.
 * The row is that of TenantPartnersPage.rowOf: id, kind, partnerId, partner, state, message, since, sinceText.
 */
Item {
	id: partnerCard

	property var row: null
	property var tenantData: null
	property var stateManager: null
	property var contractsApiClient: null
	// The organization may remove a partner from its address book
	property bool canRemove: false

	readonly property string partnerName: partnerCard.row ? partnerCard.row.partner : ""
	readonly property string kind: partnerCard.row ? partnerCard.row.kind : ""
	readonly property bool showsContracts: !!partnerCard.contractsApiClient && !!partnerCard.stateManager
		&& partnerCard.stateManager.canViewContracts === true && partnerCard.row !== null && partnerCard.row.partnerId !== ""

	signal removeRequested()

	function updatePages() {
		pages.clear()
		pages.addPage("Summary", qsTr("Summary"), summaryPageComp, "Icons/Info")
		if (partnerCard.showsContracts)
			pages.addPage("Contracts", qsTr("Contracts"), contractsPageComp, "Icons/Assignment")
		pages.activatePage(0)
	}

	onShowsContractsChanged: partnerCard.updatePages()
	Component.onCompleted: partnerCard.updatePages()

	MultiPageView {
		id: pages

		objectName: "PartnerCardPages"
		anchors.fill: parent
		tabsOnTop: true
	}

	Component {
		id: summaryPageComp

		Item {
			id: summaryPage

			Flickable {
				id: summaryFlickable

				anchors.fill: parent
				anchors.topMargin: Style.marginL
				contentHeight: summaryColumn.height
				boundsBehavior: Flickable.StopAtBounds
				clip: true

				Column {
					id: summaryColumn

					width: summaryFlickable.width
					spacing: Style.marginL

					GroupElementView {
						width: parent.width

						TextElementView {
							objectName: "PartnerStateText"
							name: qsTr("Connection")
							text: partnerCard.row ? partnerCard.row.state : ""
						}

						TextElementView {
							objectName: "PartnerSinceText"
							visible: partnerCard.row !== null && partnerCard.row.sinceText !== ""
							name: partnerCard.kind === "partner" ? qsTr("In the address book since") : qsTr("Sent")
							text: partnerCard.row ? partnerCard.row.sinceText : ""
						}

						TextElementView {
							objectName: "PartnerMessageText"
							visible: partnerCard.row !== null && partnerCard.row.message !== ""
							name: qsTr("Message")
							text: partnerCard.row ? partnerCard.row.message : ""
						}

						ButtonElementView {
							objectName: "PartnerContractsButton"
							visible: partnerCard.showsContracts
							name: qsTr("Contracts")
							description: qsTr("The terms of the cooperation with the partner are agreed in contracts.")
							text: qsTr("Show")
							onClicked: pages.activatePage(pages.getIndexById("Contracts"))
						}
					}

					// What cannot be taken back is apart from the rest, with its consequence
					GroupElementView {
						width: parent.width
						visible: partnerCard.kind === "partner" && partnerCard.canRemove

						ButtonElementView {
							objectName: "PartnerRemoveButton"
							name: qsTr("Remove from the address book")
							description: qsTr("The contracts with the organization stay in force.")
							text: qsTr("Remove…")
							onClicked: partnerCard.removeRequested()
						}
					}
				}
			}
		}
	}

	Component {
		id: contractsPageComp

		TenantContractsPage {
			model: partnerCard.tenantData
			stateManager: partnerCard.stateManager
			contractsApiClient: partnerCard.contractsApiClient
			counterpartyId: partnerCard.row ? partnerCard.row.partnerId : ""
			counterpartyName: partnerCard.partnerName
			counterpartyFixed: true
		}
	}
}
