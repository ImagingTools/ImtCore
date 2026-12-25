// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtauthgui 1.0

/**
 * TenantAuditLogPage
 *
 * The audit log of one log type ("Application" or "Security") of the organization, read-only.
 * The server filters by the severity, the period and the text and gives the entries page by page, the newest first.
 * A page of TenantEditor.
 */
Item {
	id: auditPage

	anchors.fill: parent

	// TenantData of the organization
	property var model: null
	property var stateManager: null
	// TenantManagementApiClient
	property var apiClient: null

	// "Application" or "Security"
	property string logType: "Application"
	property string titleText: qsTr("Audit log")
	property string descriptionText: ""
	property int pageSize: 50

	property int __offset: 0
	property int __requestedOffset: 0
	property int __totalCount: 0
	property var __rows: []
	property bool __loading: false
	property string __errorText: ""
	// Set when a filter changed while the page was hidden
	property bool __refreshPending: false
	// The filters are set up; before, their changes load nothing
	property bool __ready: false

	readonly property string tenantId: auditPage.model && auditPage.model.m_id ? auditPage.model.m_id : ""
	readonly property bool __hasPrevious: auditPage.__offset > 0
	readonly property bool __hasNext: auditPage.__offset + auditPage.pageSize < auditPage.__totalCount

	function refresh() {
		auditPage.__requestedOffset = 0
		auditPage.__offset = 0
		auditPage.__rows = []
		auditPage.__totalCount = 0
		auditPage.__load()
	}

	function __load() {
		if (!auditPage.visible) {
			auditPage.__refreshPending = true
			return
		}
		if (!auditPage.apiClient || auditPage.tenantId === "")
			return
		// "All" stands for no period: a choice needs an id
		var period = periodChoices.idAt(periodCb.currentIndex)
		if (period === "All")
			period = ""
		auditPage.__loading = true
		auditPage.__errorText = ""
		auditPage.apiClient.fetchAuditMessages(auditPage.tenantId,
					auditPage.logType,
					Number(severityChoices.idAt(severityCb.currentIndex)),
					searchField.text.trim(),
					period,
					auditPage.__requestedOffset,
					auditPage.pageSize)
	}

	function __showPrevious() {
		auditPage.__requestedOffset = Math.max(0, auditPage.__offset - auditPage.pageSize)
		auditPage.__load()
	}

	function __showNext() {
		auditPage.__requestedOffset = auditPage.__offset + auditPage.pageSize
		auditPage.__load()
	}

	function __categoryText(category) {
		if (category >= 4)
			return qsTr("Critical")
		if (category === 3)
			return qsTr("Error")
		if (category === 2)
			return qsTr("Warning")
		return qsTr("Info")
	}

	function __eventText(eventId) {
		switch (eventId) {
		case "OrganizationChanged": return qsTr("Organization changed")
		case "OrganizationActivated": return qsTr("Organization activated")
		case "OrganizationDeactivated": return qsTr("Organization deactivated")
		case "MemberAdded": return qsTr("Member added")
		case "MemberRemoved": return qsTr("Member removed")
		case "MemberPermissionsChanged": return qsTr("Permissions of a member changed")
		case "OwnershipTransferred": return qsTr("Ownership transferred")
		case "InvitationCreated": return qsTr("Invitation sent")
		case "InvitationResent": return qsTr("Invitation sent again")
		case "InvitationRevoked": return qsTr("Invitation revoked")
		case "InvitationAccepted": return qsTr("Invitation accepted")
		case "InvitationRejected": return qsTr("Invitation rejected")
		case "ConnectionRequested": return qsTr("Connection requested")
		case "ConnectionApproved": return qsTr("Connection approved")
		case "ConnectionRejected": return qsTr("Connection rejected")
		case "ConnectionRequestCancelled": return qsTr("Connection request cancelled")
		case "ConnectionRemoved": return qsTr("Connection removed")
		case "ConnectionCodeRenewed": return qsTr("Connection code renewed")
		case "ConnectionsByCodeChanged": return qsTr("Connecting by code changed")
		case "PartnerOrganizationCreated": return qsTr("Partner organization created")
		case "PartnerPermissionsChanged": return qsTr("Permissions of a partner organization changed")
		case "SignIn": return qsTr("Sign-in")
		case "SignInDenied": return qsTr("Sign-in denied")
		case "SignOut": return qsTr("Sign-out")
		case "SessionEnded": return qsTr("Session ended")
		case "UserRightsChanged": return qsTr("User rights changed")
		case "SecondFactorRemoved": return qsTr("Second factor removed")
		}
		return eventId
	}

	function __tableRows(messages) {
		var rows = []
		for (var i = 0; i < messages.length; i++) {
			var message = messages[i]
			var eventText = auditPage.__eventText(message.eventId)
			if (message.isFailure)
				eventText = eventText + " · " + qsTr("failed")
			rows.push({"id": String(auditPage.__offset + i),
					   "time": Functions.dateTimeText(message.time),
					   "severity": auditPage.__categoryText(message.category),
					   "event": eventText,
					   "user": message.actorName !== "" ? message.actorName : message.actorId,
					   "subject": message.subjectName !== "" ? message.subjectName : message.subjectId,
					   "text": message.text})
		}
		return rows
	}

	function __rangeText() {
		if (auditPage.__rows.length === 0)
			return ""
		return qsTr("%1–%2 of %3")
			.arg(auditPage.__offset + 1)
			.arg(auditPage.__offset + auditPage.__rows.length)
			.arg(auditPage.__totalCount)
	}

	Component.onCompleted: {
		severityChoices.fill([{"id": "0", "name": qsTr("All severities")},
							  {"id": "2", "name": qsTr("Warnings and errors")},
							  {"id": "3", "name": qsTr("Errors only")}], "id", "name", "0")
		periodChoices.fill([{"id": "All", "name": qsTr("All time")},
							{"id": "Hour", "name": qsTr("Last hour")},
							{"id": "Day", "name": qsTr("Last 24 hours")},
							{"id": "Week", "name": qsTr("Last 7 days")},
							{"id": "Month", "name": qsTr("Last month")},
							{"id": "Year", "name": qsTr("Last year")}], "id", "name", "All")
		severityCb.currentIndex = 0
		periodCb.currentIndex = 0
		auditPage.__ready = true
		auditPage.refresh()
	}

	onVisibleChanged: {
		if (auditPage.visible && auditPage.__refreshPending) {
			auditPage.__refreshPending = false
			auditPage.__load()
		}
	}

	onTenantIdChanged: {
		if (auditPage.__ready)
			auditPage.refresh()
	}

	Connections {
		target: auditPage.apiClient

		function onAuditMessagesReceived(logType, messages, totalCount) {
			if (logType !== auditPage.logType)
				return
			auditPage.__loading = false
			auditPage.__offset = auditPage.__requestedOffset
			auditPage.__totalCount = totalCount
			auditPage.__rows = auditPage.__tableRows(messages || [])
		}

		function onAuditMessagesFailed(logType, errorMessage) {
			if (logType !== auditPage.logType)
				return
			auditPage.__loading = false
			auditPage.__requestedOffset = auditPage.__offset
			auditPage.__errorText = errorMessage
		}
	}

	ChoiceModel {
		id: severityChoices
	}

	ChoiceModel {
		id: periodChoices
	}

	// The search starts when the typing pauses
	Timer {
		id: searchTimer

		interval: 400
		repeat: false

		onTriggered: {
			auditPage.refresh()
		}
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

		BaseText {
			text: auditPage.titleText
			font.pixelSize: Style.fontSizeL
			font.bold: true
			color: Style.textColor
		}

		BaseText {
			width: headerColumn.width
			visible: auditPage.descriptionText !== ""
			wrapMode: Text.WordWrap
			text: auditPage.descriptionText
			font.pixelSize: Style.fontSizeS
			color: Style.inactiveTextColor
		}

		Row {
			id: filterRow

			spacing: Style.marginM

			ComboBox {
				id: severityCb

				width: Style.sizeHintXXS
				height: Style.controlHeightM
				model: severityChoices

				onCurrentIndexChanged: {
					if (auditPage.__ready && severityCb.currentIndex >= 0)
						auditPage.refresh()
				}
			}

			ComboBox {
				id: periodCb

				width: Style.sizeHintXXS
				height: Style.controlHeightM
				model: periodChoices

				onCurrentIndexChanged: {
					if (auditPage.__ready && periodCb.currentIndex >= 0)
						auditPage.refresh()
				}
			}

			CustomTextField {
				id: searchField

				width: Style.sizeHintXS
				height: Style.controlHeightM
				placeHolderText: qsTr("Search in event, user and text")

				onTextEdited: {
					searchTimer.restart()
				}

				onAccepted: {
					searchTimer.stop()
					auditPage.refresh()
				}
			}

			Button {
				text: qsTr("Refresh")
				enabled: !auditPage.__loading

				onClicked: {
					auditPage.__load()
				}
			}
		}

		BaseText {
			width: headerColumn.width
			visible: auditPage.__errorText !== ""
			wrapMode: Text.WordWrap
			text: auditPage.__errorText
			font.pixelSize: Style.fontSizeS
			color: Style.errorTextColor
		}
	}

	BaseText {
		anchors.top: headerColumn.bottom
		anchors.topMargin: Style.marginXL
		anchors.left: parent.left
		anchors.leftMargin: Style.marginXL
		visible: auditPage.__rows.length === 0 && !auditPage.__loading && auditPage.__errorText === ""
		text: qsTr("No entries found.")
		font.pixelSize: Style.fontSizeS
		color: Style.inactiveTextColor
	}

	Table {
		id: messagesTable

		anchors.top: headerColumn.bottom
		anchors.topMargin: Style.marginM
		anchors.left: parent.left
		anchors.leftMargin: Style.marginXL
		anchors.right: parent.right
		anchors.rightMargin: Style.marginXL
		anchors.bottom: pagingRow.top
		anchors.bottomMargin: Style.marginM

		visible: auditPage.__rows.length > 0
		selectable: false
		elements: auditPage.__rows
	}

	TableHeaders {
		id: messagesHeaders

		Component.onCompleted: {
			messagesHeaders.addHeader("time", qsTr("Time"), false, false)
			messagesHeaders.addHeader("severity", qsTr("Severity"), false, false)
			messagesHeaders.addHeader("event", qsTr("Event"), false, false)
			messagesHeaders.addHeader("user", qsTr("User"), false, false)
			messagesHeaders.addHeader("subject", qsTr("Subject"), false, false)
			messagesHeaders.addHeader("text", qsTr("Details"), false, false)
			messagesTable.headers = messagesHeaders
			messagesTable.setColumnWidthPercent("time", 12)
			messagesTable.setColumnWidthPercent("severity", 7)
			messagesTable.setColumnWidthPercent("event", 20)
			messagesTable.setColumnWidthPercent("user", 12)
			messagesTable.setColumnWidthPercent("subject", 14)
		}
	}

	Row {
		id: pagingRow

		anchors.bottom: parent.bottom
		anchors.bottomMargin: Style.marginXL
		anchors.right: parent.right
		anchors.rightMargin: Style.marginXL
		spacing: Style.marginM
		visible: auditPage.__totalCount > 0

		BaseText {
			anchors.verticalCenter: pagingRow.verticalCenter
			text: auditPage.__rangeText()
			font.pixelSize: Style.fontSizeS
			color: Style.inactiveTextColor
		}

		Button {
			text: qsTr("Newer")
			enabled: auditPage.__hasPrevious && !auditPage.__loading

			onClicked: {
				auditPage.__showPrevious()
			}
		}

		Button {
			text: qsTr("Older")
			enabled: auditPage.__hasNext && !auditPage.__loading

			onClicked: {
				auditPage.__showNext()
			}
		}
	}
}
