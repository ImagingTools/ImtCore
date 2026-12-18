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

	readonly property var apiClient: membersPage.editor ? membersPage.editor.contractsApiClient : null
	readonly property var __contract: membersPage.editor ? membersPage.editor.contract : null
	readonly property string contractKey: membersPage.__contract !== null ? (membersPage.__contract.id || "") : ""
	readonly property string tenantKey: membersPage.editor ? membersPage.editor.tenantId : ""
	readonly property bool canRead: !!membersPage.editor && membersPage.editor.canViewMembers === true
	readonly property string scopeKey: membersPage.canRead && membersPage.tenantKey !== "" && membersPage.contractKey !== ""
		? JSON.stringify([membersPage.tenantKey, membersPage.contractKey]) : ""
	readonly property bool __isAcceptanceRequired: membersPage.__contract !== null && membersPage.__contract.personalAcceptanceRequired === true
	readonly property bool __canRemind: membersPage.editor !== null && membersPage.editor.canEdit && membersPage.editor.isConcluded
		&& membersPage.canRead && membersPage.__isAcceptanceRequired && membersPage.__unansweredCount > 0

	property var memberRows: []
	property int __memberCount: 0
	property int __acceptedCount: 0
	// The users the reminder goes to: a refusal is an answer too
	property int __unansweredCount: 0
	readonly property int __pageSize: 50
	property int __offset: 0
	property bool __loading: false
	property bool __refreshNeeded: false

	property int __requestGeneration: 0

	// The editor asks for it when the page is made and after every read of the contract: these and the change of the
	// contract in the same round give one read
	function updateGui() {
		Qt.callLater(membersPage.__updateIfVisible)
	}

	function __read() {
		if (!membersPage.apiClient || membersPage.scopeKey === "")
			return
		if (membersPage.__loading) {
			membersPage.__refreshNeeded = true
			return
		}
		membersPage.__loading = true
		var generation = ++membersPage.__requestGeneration
		var scope = membersPage.scopeKey
		var client = membersPage.apiClient
		var offset = membersPage.__offset
		client.fetchContractMembers(membersPage.tenantKey, membersPage.contractKey, offset, membersPage.__pageSize, function(data, errorText) {
			if (!membersPage || generation !== membersPage.__requestGeneration || scope !== membersPage.scopeKey
					|| client !== membersPage.apiClient)
				return
			membersPage.__loading = false
			var refreshNeeded = membersPage.__refreshNeeded
			membersPage.__refreshNeeded = false
			if (data) {
				membersPage.__memberCount = data.memberCount || 0
				membersPage.__acceptedCount = data.acceptedCount || 0
				membersPage.__unansweredCount = data.unansweredCount || 0
				membersPage.memberRows = membersPage.__rowsOf(data.members || [])
				if (offset > 0 && offset >= membersPage.__memberCount) {
					membersPage.__offset = Math.floor(Math.max(0, membersPage.__memberCount - 1) / membersPage.__pageSize) * membersPage.__pageSize
					refreshNeeded = true
				}
			} else {
				membersPage.memberRows = []
				membersPage.__memberCount = 0
				membersPage.__acceptedCount = 0
				membersPage.__unansweredCount = 0
				if (errorText)
					PopupManager.addErrorMessage(errorText, true)
			}
			if (refreshNeeded)
				membersPage.__read()
		})
	}

	function __resetRead() {
		membersPage.__requestGeneration++
		membersPage.__loading = false
		membersPage.__refreshNeeded = false
		membersPage.__offset = 0
		membersPage.memberRows = []
		membersPage.__memberCount = 0
		membersPage.__acceptedCount = 0
		membersPage.__unansweredCount = 0
	}

	function __updateIfVisible() {
		if (membersPage.visible)
			membersPage.__read()
	}

	function __resetScope() {
		membersPage.__resetRead()
		// The client and the scope can change in the same round of bindings.
		Qt.callLater(membersPage.__updateIfVisible)
	}

	onScopeKeyChanged: membersPage.__resetScope()
	onApiClientChanged: membersPage.__resetScope()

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
		anchors.bottom: pageControls.visible ? pageControls.top : parent.bottom
		anchors.bottomMargin: Style.marginXL

		selectable: false
		elements: membersPage.memberRows
	}

	Row {
		id: pageControls
		anchors.right: parent.right
		anchors.rightMargin: Style.marginXL
		anchors.bottom: parent.bottom
		anchors.bottomMargin: Style.marginL
		spacing: Style.marginM
		visible: membersPage.__memberCount > membersPage.__pageSize

		Button {
			text: qsTr("Previous")
			enabled: !membersPage.__loading && membersPage.__offset > 0
			onClicked: {
				membersPage.__offset -= membersPage.__pageSize
				membersPage.__read()
			}
		}
		Button {
			text: qsTr("Next")
			enabled: !membersPage.__loading && membersPage.__offset + membersPage.__pageSize < membersPage.__memberCount
			onClicked: {
				membersPage.__offset += membersPage.__pageSize
				membersPage.__read()
			}
		}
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
