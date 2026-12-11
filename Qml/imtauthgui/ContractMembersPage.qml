// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtauthgui 1.0

/**
 * ContractMembersPage
 *
 * The users of the groups bound by an internal contract and their answers to its terms.
 * A page of ContractView: the users who have not answered are reminded from here.
 */
Item {
	id: membersPage

	anchors.fill: parent

	// ContractView
	property var editor: null

	readonly property var __apiClient: membersPage.editor ? membersPage.editor.contractsApiClient : null
	readonly property var __contract: membersPage.editor ? membersPage.editor.contract : null
	readonly property string __contractId: membersPage.__contract !== null ? (membersPage.__contract.id || "") : ""
	readonly property bool __isAcceptanceRequired: membersPage.__contract !== null && membersPage.__contract.personalAcceptanceRequired === true
	readonly property bool __canRemind: membersPage.editor !== null && membersPage.editor.canEdit && membersPage.editor.isConcluded
		&& membersPage.__isAcceptanceRequired && membersPage.__unansweredCount > 0

	property var memberRows: []
	property int __memberCount: 0
	property int __acceptedCount: 0
	// The users the reminder goes to: a refusal is an answer too
	property int __unansweredCount: 0

	function updateGui() {
		if (membersPage.__apiClient && membersPage.__contractId !== "")
			membersPage.__apiClient.fetchContractMembers(membersPage.editor.tenantId, membersPage.__contractId)
	}

	function __rowsOf(members) {
		var rows = []
		for (var i = 0; i < members.length; i++) {
			var member = members[i]
			rows.push({"id": member.userId,
					   "user": member.userName || member.userId,
					   "groups": (member.groupNames || []).join(", "),
					   "state": membersPage.__isAcceptanceRequired ? ContractTexts.memberStateText(member.state) : "",
					   "answered": membersPage.__isAcceptanceRequired ? ContractTexts.dateText(member.answeredAt) : "",
					   "comment": member.comment || ""})
		}
		return rows
	}

	Connections {
		target: membersPage.__apiClient

		function onContractMembersReceived(contractId) {
			if (contractId !== membersPage.__contractId)
				return
			membersPage.__memberCount = membersPage.__apiClient.contractMemberCount
			membersPage.__acceptedCount = membersPage.__apiClient.contractMembersAcceptedCount
			var members = membersPage.__apiClient.contractMembers || []
			var unanswered = 0
			for (var i = 0; i < members.length; i++) {
				if (members[i].state === "Pending" || members[i].state === "Transition")
					unanswered++
			}
			membersPage.__unansweredCount = unanswered
			membersPage.memberRows = membersPage.__rowsOf(members)
		}

		// A reminder or an answer changes the contract: the answers are read again
		function onContractReceived(contractId) {
			if (membersPage.visible && contractId === membersPage.__contractId)
				membersPage.updateGui()
		}
	}

	onVisibleChanged: {
		if (membersPage.visible)
			membersPage.updateGui()
	}

	Column {
		id: headerColumn

		anchors.top: parent.top
		anchors.topMargin: Style.marginXL
		anchors.left: parent.left
		anchors.leftMargin: Style.marginXL
		anchors.right: parent.right
		anchors.rightMargin: Style.marginXL

		spacing: Style.marginM

		Item {
			width: parent.width
			height: Math.max(summaryColumn.height, remindButton.height)

			Column {
				id: summaryColumn

				anchors.left: parent.left
				anchors.right: remindButton.left
				anchors.rightMargin: Style.marginL
				anchors.verticalCenter: parent.verticalCenter

				spacing: Style.marginXS

				BaseText {
					width: parent.width
					wrapMode: Text.WordWrap
					text: membersPage.__isAcceptanceRequired
						  ? qsTr("Accepted by %1 of %2").arg(membersPage.__acceptedCount).arg(membersPage.__memberCount)
						  : membersPage.__memberCount === 1 ? qsTr("1 user") : qsTr("%1 users").arg(membersPage.__memberCount)
					font.pixelSize: Style.fontSizeM
					font.bold: true
					color: Style.textColor
				}

				// With the acceptance the state of the contract tells it already
				BaseText {
					width: parent.width
					visible: !membersPage.__isAcceptanceRequired
					wrapMode: Text.WordWrap
					text: qsTr("The contract needs no acceptance: the users of the groups get its permissions while it is in force.")
					font.pixelSize: Style.fontSizeS
					color: Style.inactiveTextColor
				}
			}

			Button {
				id: remindButton
				anchors.right: parent.right
				anchors.verticalCenter: parent.verticalCenter
				visible: membersPage.__canRemind
				enabled: membersPage.editor ? !membersPage.editor.isBusy : false
				text: qsTr("Remind")
				tooltipText: qsTr("The users who have not answered are reminded")
				onClicked: {
					membersPage.editor.run("RemindContractMembers", "")
				}
			}
		}
	}

	Table {
		id: membersTable

		anchors.top: headerColumn.bottom
		anchors.topMargin: Style.marginM
		anchors.left: parent.left
		anchors.leftMargin: Style.marginXL
		anchors.right: parent.right
		anchors.rightMargin: Style.marginXL
		anchors.bottom: parent.bottom
		anchors.bottomMargin: Style.marginXL

		selectable: false
		elements: membersPage.memberRows
	}

	TableHeaders {
		id: membersHeaders

		Component.onCompleted: {
			addHeader("user", qsTr("User"), false, false)
			addHeader("groups", qsTr("Groups"), false, false)
			addHeader("state", qsTr("Answer"), false, false)
			addHeader("answered", qsTr("Answered"), false, false)
			addHeader("comment", qsTr("Reason"), false, false)
			membersTable.headers = membersHeaders
		}
	}
}
