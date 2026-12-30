// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtauthgui 1.0

/**
 * ContractJournalPage
 *
 * The journal of a contract as the organization sees it: what every party did, and the internal entries of its own.
 * A page of ContractView. A journal gets a record for every answer of a user, so it is read a page at a time,
 * the newest first, and can be narrowed to a kind of records.
 */
Item {
	id: journalPage

	anchors.fill: parent

	// ContractView
	property var editor: null

	readonly property var apiClient: journalPage.editor ? journalPage.editor.contractsApiClient : null
	readonly property var __contract: journalPage.editor ? journalPage.editor.contract : null
	readonly property string contractKey: journalPage.__contract ? (journalPage.__contract.id || "") : ""
	readonly property string tenantKey: journalPage.editor ? (journalPage.editor.tenantId || "") : ""
	// The journal is of the organization, not of a member
	readonly property bool canRead: !!journalPage.editor && journalPage.editor.isMemberView !== true
	// The kind of the records, an id of ContractTexts.journalFilterItems()
	property string filterId: "All"
	readonly property string scopeKey: journalPage.canRead && journalPage.tenantKey !== "" && journalPage.contractKey !== ""
		? JSON.stringify([journalPage.tenantKey, journalPage.contractKey, journalPage.filterId]) : ""

	property var eventRows: []
	property int __totalCount: 0
	readonly property int __pageSize: 50
	property int __offset: 0
	property bool __loading: false
	property bool __refreshNeeded: false
	property int __requestGeneration: 0

	// The editor asks for it when the page is made and after every read of the contract: a change of the contract
	// and these in the same round give one read
	function updateGui() {
		Qt.callLater(journalPage.__updateIfVisible)
	}

	function __read() {
		if (!journalPage.apiClient || journalPage.scopeKey === "")
			return
		if (journalPage.__loading) {
			journalPage.__refreshNeeded = true
			return
		}
		journalPage.__loading = true
		var generation = ++journalPage.__requestGeneration
		var scope = journalPage.scopeKey
		var client = journalPage.apiClient
		var offset = journalPage.__offset
		var request = {"eventTypes": ContractTexts.journalFilterTypes(journalPage.filterId), "offset": offset, "count": journalPage.__pageSize}
		client.fetchEvents(journalPage.tenantKey, journalPage.contractKey, request, function(data, errorText) {
			if (!journalPage || generation !== journalPage.__requestGeneration || scope !== journalPage.scopeKey
					|| client !== journalPage.apiClient)
				return
			journalPage.__loading = false
			var refreshNeeded = journalPage.__refreshNeeded
			journalPage.__refreshNeeded = false
			if (data) {
				journalPage.__totalCount = data.totalCount || 0
				journalPage.eventRows = journalPage.__rowsOf(data.events || [])
				// The journal of a page behind the end, e.g. after a narrower filter: the last page is read
				if (offset > 0 && offset >= journalPage.__totalCount) {
					journalPage.__offset = Math.floor(Math.max(0, journalPage.__totalCount - 1) / journalPage.__pageSize) * journalPage.__pageSize
					refreshNeeded = true
				}
			} else {
				journalPage.eventRows = []
				journalPage.__totalCount = 0
				if (errorText)
					PopupManager.addErrorMessage(errorText, true)
			}
			if (refreshNeeded)
				journalPage.__read()
		})
	}

	function __resetRead() {
		journalPage.__requestGeneration++
		journalPage.__loading = false
		journalPage.__refreshNeeded = false
		journalPage.__offset = 0
		journalPage.eventRows = []
		journalPage.__totalCount = 0
	}

	function __updateIfVisible() {
		if (journalPage.visible)
			journalPage.__read()
	}

	function __resetScope() {
		journalPage.__resetRead()
		// The client and the scope can change in the same round of bindings
		Qt.callLater(journalPage.__updateIfVisible)
	}

	onScopeKeyChanged: journalPage.__resetScope()
	onApiClientChanged: journalPage.__resetScope()

	onVisibleChanged: {
		if (journalPage.visible)
			journalPage.updateGui()
	}

	function __rowsOf(events) {
		var rows = []
		for (var i = 0; i < events.length; i++) {
			var event = events[i]
			rows.push({"id": event.id || String(journalPage.__offset + i),
					   "time": ContractTexts.dateTimeText(event.time),
					   "event": ContractTexts.eventText(event.eventType) + (event.isPrivate ? " · " + qsTr("internal") : ""),
					   "organization": event.tenantName || "",
					   "user": event.userName || "",
					   "comment": event.comment || ""})
		}
		return rows
	}

	ChoiceModel {
		id: filterChoices
		Component.onCompleted: {
			filterChoices.fill(ContractTexts.journalFilterItems(), "id", "name", "All")
		}
	}

	Item {
		id: headerItem

		anchors.top: parent.top
		anchors.topMargin: Style.marginXL
		anchors.left: parent.left
		anchors.leftMargin: Style.marginXL
		anchors.right: parent.right
		anchors.rightMargin: Style.marginXL

		height: filterCb.height

		BaseText {
			anchors.left: parent.left
			anchors.right: filterCb.left
			anchors.rightMargin: Style.marginL
			anchors.verticalCenter: parent.verticalCenter
			elide: Text.ElideRight
			text: journalPage.__totalCount === 0
				  ? (journalPage.__loading ? "" : (journalPage.filterId === "All" ? qsTr("No entries yet.") : qsTr("No entries of this kind.")))
				  : journalPage.__totalCount === 1 ? qsTr("1 entry") : qsTr("%1 entries").arg(journalPage.__totalCount)
			font.pixelSize: Style.fontSizeS
			color: Style.inactiveTextColor
		}

		ComboBox {
			id: filterCb
			objectName: "ContractJournalFilter"
			anchors.right: parent.right
			anchors.verticalCenter: parent.verticalCenter
			width: Style.sizeHintXXS
			height: Style.controlHeightM
			model: filterChoices
			currentIndex: 0
			tooltipText: qsTr("The kind of the entries shown")
			onCurrentIndexChanged: {
				var id = filterChoices.idAt(filterCb.currentIndex)
				journalPage.filterId = id === "" ? "All" : id
			}
		}
	}

	Table {
		id: eventsTable

		anchors.top: headerItem.bottom
		anchors.topMargin: Style.marginM
		anchors.left: parent.left
		anchors.leftMargin: Style.marginXL
		anchors.right: parent.right
		anchors.rightMargin: Style.marginXL
		anchors.bottom: pageControls.visible ? pageControls.top : parent.bottom
		anchors.bottomMargin: Style.marginXL

		visible: journalPage.eventRows.length > 0
		selectable: false
		elements: journalPage.eventRows
	}

	Row {
		id: pageControls
		anchors.right: parent.right
		anchors.rightMargin: Style.marginXL
		anchors.bottom: parent.bottom
		anchors.bottomMargin: Style.marginL
		spacing: Style.marginM
		visible: journalPage.__totalCount > journalPage.__pageSize

		BaseText {
			anchors.verticalCenter: parent.verticalCenter
			text: qsTr("%1-%2 of %3").arg(journalPage.__offset + 1)
				  .arg(Math.min(journalPage.__offset + journalPage.__pageSize, journalPage.__totalCount)).arg(journalPage.__totalCount)
			font.pixelSize: Style.fontSizeS
			color: Style.inactiveTextColor
		}
		Button {
			objectName: "ContractJournalPrevious"
			text: qsTr("Newer")
			enabled: !journalPage.__loading && journalPage.__offset > 0
			onClicked: {
				journalPage.__offset = Math.max(0, journalPage.__offset - journalPage.__pageSize)
				journalPage.__read()
			}
		}
		Button {
			objectName: "ContractJournalNext"
			text: qsTr("Older")
			enabled: !journalPage.__loading && journalPage.__offset + journalPage.__pageSize < journalPage.__totalCount
			onClicked: {
				journalPage.__offset += journalPage.__pageSize
				journalPage.__read()
			}
		}
	}

	TableHeaders {
		id: eventsHeaders

		Component.onCompleted: {
			addHeader("time", qsTr("Time"), false, false)
			addHeader("event", qsTr("Event"), false, false)
			addHeader("organization", qsTr("Organization"), false, false)
			addHeader("user", qsTr("User"), false, false)
			addHeader("comment", qsTr("Comment"), false, false)
			eventsTable.headers = eventsHeaders
		}
	}
}
