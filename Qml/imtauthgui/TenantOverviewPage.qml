// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtauthgui 1.0

/**
 * TenantOverviewPage
 *
 * The first section of an organization: what waits for its answer, with a button to the section that answers it,
 * and the quick actions. The counts are those of the badges of the menu, which the editor keeps current.
 * A row shows only for a section the editor shows (shownPageIds) and only while something waits there.
 */
ViewBase {
	id: overviewPage

	commandsPanelVisible: false
	contentColor: Style.baseColor

	// The ids of the pages the editor shows: a row or a quick action leads only to one of them
	property var shownPageIds: []

	// -1 while unknown, -2 when it could not be read
	property int partnerRequestCount: -1
	property int userRequestCount: -1
	property int proposalCount: -1

	readonly property int waitingCount: Math.max(0, overviewPage.partnerRequestCount) + Math.max(0, overviewPage.userRequestCount)
		+ Math.max(0, overviewPage.proposalCount)
	readonly property bool isLoading: (overviewPage.__shows("AddressBook") && overviewPage.partnerRequestCount === -1)
		|| (overviewPage.__shows("UserConnections") && overviewPage.userRequestCount === -1)
		|| (overviewPage.__shows("ContractProposals") && overviewPage.proposalCount === -1)
	readonly property bool hasReadError: (overviewPage.__shows("AddressBook") && overviewPage.partnerRequestCount === -2)
		|| (overviewPage.__shows("UserConnections") && overviewPage.userRequestCount === -2)
		|| (overviewPage.__shows("ContractProposals") && overviewPage.proposalCount === -2)

	signal openPageRequested(string pageId)

	function __shows(pageId) {
		return overviewPage.shownPageIds.indexOf(pageId) >= 0
	}

	// What the list says when nothing in it waits
	function emptyText(isLoading, hasReadError) {
		if (isLoading)
			return qsTr("Loading…")
		if (hasReadError)
			return qsTr("The requests could not be read. Open the sections to see them.")
		return qsTr("Nothing waits for the answer of the organization.")
	}

	CustomScrollbar {
		id: scrollbar

		z: 100
		anchors.right: flickable.right
		anchors.top: flickable.top
		anchors.bottom: flickable.bottom
		secondSize: Style.marginM
		targetItem: flickable
	}

	Flickable {
		id: flickable

		anchors.fill: parent
		anchors.margins: Style.marginXL
		contentHeight: overviewColumn.height
		boundsBehavior: Flickable.StopAtBounds
		clip: true

		Column {
			id: overviewColumn

			width: flickable.width
			spacing: Style.marginL

			BaseText {
				width: parent.width
				wrapMode: Text.WordWrap
				text: qsTr("What waits for the answer of the organization. A button opens the section where it is answered.")
				font.pixelSize: Style.fontSizeS
				color: Style.inactiveTextColor
			}

			BaseText {
				id: waitingHeader

				objectName: "OverviewWaitingHeader"
				text: overviewPage.waitingCount > 0 ? qsTr("Waiting for your answer (%1)").arg(overviewPage.waitingCount) : qsTr("Waiting for your answer")
				font.pixelSize: Style.fontSizeL
				font.bold: true
			}

			Rectangle {
				id: waitingFrame

				width: parent.width
				height: waitingColumn.height
				color: Style.baseColor
				border.color: Style.borderColor
				border.width: 1
				radius: Style.radiusM

				Column {
					id: waitingColumn

					width: parent.width

					TenantOverviewRow {
						id: partnerRow

						objectName: "OverviewPartnerRequests"
						width: parent.width
						visible: overviewPage.partnerRequestCount > 0
						kind: qsTr("Partner")
						badgeColor: Style.attentionSubtleColor
						badgeTextColor: Style.attentionColor
						title: qsTr("%n organization(s) ask to join the address book", "", overviewPage.partnerRequestCount)
						description: qsTr("Accept or decline each request in the address book.")
						onOpenClicked: overviewPage.openPageRequested("AddressBook")
					}

					TenantOverviewRow {
						id: userRow

						objectName: "OverviewUserRequests"
						width: parent.width
						visible: overviewPage.userRequestCount > 0
						kind: qsTr("User")
						badgeColor: Style.attentionSubtleColor
						badgeTextColor: Style.attentionColor
						title: qsTr("%n user(s) ask to connect", "", overviewPage.userRequestCount)
						description: qsTr("Accept or decline each request in the connected users.")
						onOpenClicked: overviewPage.openPageRequested("UserConnections")
					}

					TenantOverviewRow {
						id: proposalRow

						objectName: "OverviewProposals"
						width: parent.width
						visible: overviewPage.proposalCount > 0
						kind: qsTr("Proposal")
						badgeColor: Style.doneSubtleColor
						badgeTextColor: Style.doneColor
						title: qsTr("%n proposal(s) of users wait for the review", "", overviewPage.proposalCount)
						description: qsTr("A user proposes a contract to the organization.")
						onOpenClicked: overviewPage.openPageRequested("ContractProposals")
					}

					BaseText {
						id: emptyText

						objectName: "OverviewEmptyText"
						width: parent.width
						height: implicitHeight + 2 * Style.marginL
						visible: overviewPage.waitingCount === 0
						verticalAlignment: Text.AlignVCenter
						leftPadding: Style.marginL
						rightPadding: Style.marginL
						wrapMode: Text.WordWrap
						text: overviewPage.emptyText(overviewPage.isLoading, overviewPage.hasReadError)
						color: Style.inactiveTextColor
					}
				}
			}

			Row {
				id: quickActionsRow

				objectName: "OverviewQuickActions"
				spacing: Style.marginS
				visible: membersButton.visible || addressBookButton.visible || contractsButton.visible

				BaseText {
					anchors.verticalCenter: parent.verticalCenter
					text: qsTr("Quick actions:")
					font.pixelSize: Style.fontSizeS
					color: Style.inactiveTextColor
				}

				Button {
					id: membersButton

					objectName: "OverviewMembersButton"
					visible: overviewPage.__shows("Members")
					text: qsTr("Members and invitations")
					onClicked: overviewPage.openPageRequested("Members")
				}

				Button {
					id: addressBookButton

					objectName: "OverviewAddressBookButton"
					visible: overviewPage.__shows("AddressBook")
					text: qsTr("Address book")
					onClicked: overviewPage.openPageRequested("AddressBook")
				}

				Button {
					id: contractsButton

					objectName: "OverviewContractsButton"
					visible: overviewPage.__shows("Contracts")
					text: qsTr("Contracts")
					onClicked: overviewPage.openPageRequested("Contracts")
				}
			}
		}
	}
}
