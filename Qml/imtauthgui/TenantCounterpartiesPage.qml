// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtdocgui 1.0
import imtauthgui 1.0

/**
 * TenantCounterpartiesPage
 *
 * The first page of the partners: the organizations this one is bound to by its contracts, with how many contracts are
 * in force, being agreed and ended, since when and whether they are in the address book. Read a portion at a time
 * (CounterpartyListDataProvider): the server searches, orders by name and counts. A row opens the contracts with that
 * counterparty. Drafts, rejected and cancelled contracts bind nothing.
 */
SimpleCollectionPage {
	id: counterpartiesPage

	entityName: qsTr("Counterparty")
	entityNamePlural: qsTr("Counterparties")
	descriptionText: qsTr("The organizations you have contracts with. Open one to see the contracts with it.")
	filterPlaceholder: qsTr("Name of the organization")
	emptyText: counterpartiesPage.filterText !== "" ? qsTr("No organizations match the filter") : counterpartiesPage.activeOnly ? qsTr("No contract in force binds you to another organization")
		: qsTr("No contract binds you to another organization yet")
	showCreateButton: false
	canOpenItems: true

	// The transport of the contracts (ContractsApiClient)
	property var contractsApiClient: null
	// Only the ones with a contract signed or in force
	property bool activeOnly: false
	onActiveOnlyChanged: counterpartiesPage.__reloadFromStart()

	// The contracts with a counterparty are asked to be shown
	signal contractsRequested(string counterpartyId, string counterpartyName)

	readonly property string listTenantId: counterpartiesPage.model && counterpartiesPage.model.m_id ? String(counterpartiesPage.model.m_id) : ""

	editPermissionIds: ["/OrganizationManagement/Contracts/View"]

	dataProvider: CounterpartyListDataProvider {
		id: counterpartiesProvider
		contractsApiClient: counterpartiesPage.contractsApiClient
		tenantId: counterpartiesPage.listTenantId
		activeOnly: counterpartiesPage.activeOnly
		rowBuilder: counterpartiesPage
	}

	columnIds: ["name", "kindText", "contractsText", "statusText", "sinceText", "addressBookText"]
	columnNames: [qsTr("Name"), qsTr("Kind"), qsTr("Contracts"), qsTr("Status"), qsTr("Since"), qsTr("Address book")]

	// The numbers of the contracts are the longest text
	columnWidthPercents: [20, 13, 30, 13, 12, 12]

	headerButtonsComponent: counterpartyButtonsComp

	readonly property var __selectedItem: counterpartiesPage.selectionManager && counterpartiesPage.selectionManager.selectedIds.length === 1
		? counterpartiesPage.__findItemById(counterpartiesPage.selectionManager.selectedIds[0]) : null

	Component {
		id: counterpartyButtonsComp

		Flow {
			id: counterpartyButtons

			width: Math.min(counterpartiesPage.commandsLineWidth(counterpartyButtons), counterpartiesPage.contentWidth)
			spacing: Style.marginL

			CheckBox {
				id: activeOnlyFilter
				objectName: "CounterpartiesActiveOnlyFilter"
				text: qsTr("Contracts in force only")
				checkState: counterpartiesPage.activeOnly ? Qt.Checked : Qt.Unchecked
				onCheckStateChanged: counterpartiesPage.activeOnly = checkState === Qt.Checked
			}

			Text {
				objectName: "CounterpartyContractsButton"
				text: qsTr("Contracts")
				width: Math.min(implicitWidth, counterpartiesPage.contentWidth)
				// Stands in the middle of the filter beside it
				height: Math.max(implicitHeight, activeOnlyFilter.height)
				verticalAlignment: Text.AlignVCenter
				elide: Text.ElideRight
				font.pixelSize: Style.fontSizeM
				font.bold: true
				color: counterpartiesPage.__selectedItem ? Style.linkColor : Style.inactiveTextColor
				opacity: counterpartiesPage.__selectedItem ? 1.0 : 0.5

				ClickArea {
					anchors.fill: parent
					anchors.margins: -Style.spacingXS
					enabled: counterpartiesPage.__selectedItem !== null
					onClicked: {
						counterpartiesPage.openItem(counterpartiesPage.__selectedItem.id)
					}
				}
			}
		}
	}

	onListTenantIdChanged: counterpartiesPage.__reloadFromStart()
	onContractsApiClientChanged: counterpartiesPage.__reloadFromStart()

	// After the bindings of the provider took the new organization or filter
	function __reloadFromStart() {
		if (counterpartiesPage.selectionManager)
			counterpartiesPage.selectionManager.clear()
		// One read with the one the page schedules for a new provider in the same step
		counterpartiesPage.scheduleRefresh()
	}

	// The loaded rows are read again and kept until the answer, so the list keeps its place
	function __reloadKept() {
		// A read from the start is coming: it reads the rows anyway
		if (counterpartiesPage.__refreshScheduled)
			return
		if (counterpartiesPage.visible)
			counterpartiesProvider.reload()
		else
			counterpartiesPage.refresh()
	}

	function updateGui() {
		counterpartiesPage.__reloadKept()
	}

	function openItem(itemId) {
		var item = counterpartiesPage.__findItemById(itemId)
		if (item)
			counterpartiesPage.contractsRequested(item.id, item.name)
	}

	// Builds the row of one counterparty of a page; the provider calls it for every counterparty it receives
	function rowOf(counterparty) {
		var active = counterparty.activeContractCount || 0
		var pending = counterparty.pendingContractCount || 0
		var ended = counterparty.endedContractCount || 0
		var row = {}
		row.id = counterparty.id
		row.name = counterparty.name || counterparty.id
		row.title = row.name
		row.kindText = qsTr("Organization")
		var parts = []
		if (active > 0)
			parts.push(qsTr("%n in force", "", active))
		if (pending > 0)
			parts.push(qsTr("%n being agreed", "", pending))
		if (ended > 0)
			parts.push(qsTr("%n ended", "", ended))
		row.contractsText = parts.join(" · ")
		if (active > 0)
			row.statusText = qsTr("Partner")
		else if (pending > 0)
			row.statusText = qsTr("Being agreed")
		else
			row.statusText = qsTr("Former partner")
		if (counterparty.isActive === false)
			row.statusText = row.statusText + " · " + qsTr("organization inactive")
		row.sinceText = counterparty.since ? ContractTexts.dateText(counterparty.since) : ""
		row.addressBookText = counterparty.isInAddressBook ? qsTr("Yes") : ""
		return row
	}

	// A contract changed, or the connection came back (empty ID): the loaded rows are read again
	Connections {
		target: counterpartiesPage.contractsApiClient

		function onContractNotified(contractId, tenantId) {
			if (tenantId !== "" && tenantId !== counterpartiesPage.listTenantId)
				return
			counterpartiesPage.__reloadKept()
		}
	}
}
