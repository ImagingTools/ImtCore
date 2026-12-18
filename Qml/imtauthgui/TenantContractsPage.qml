// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtdocgui 1.0
import imtauthgui 1.0

/**
 * TenantContractsPage
 *
 * One list for the organization and the user's own group contracts, read a portion at a time (ContractListDataProvider):
 * the server selects, searches, orders by the last change and counts them. A user who may not view the contracts of the
 * organization gets only those of its groups. The organization state and the user's own answer are independent.
 */
SimpleCollectionPage {
	id: contractsPage

	entityName: qsTr("Contract")
	entityNamePlural: qsTr("Contracts")
	createButtonText: qsTr("+ New contract")
	descriptionText: contractsPage.canEdit
		? qsTr("Contracts with partner organizations, with your groups and with users. My groups shows the contracts that apply to you personally.")
		: qsTr("Contracts that apply to your groups. If an active contract requires your acceptance, you receive its permissions only after you accept.")
	emptyText: !contractsPage.canEdit || contractsPage.myGroupsOnly ? qsTr("No contract applies to your groups") : qsTr("No contracts")
	showCreateButton: contractsPage.canEdit
	canOpenItems: true
	useOpenItemForButton: true
	openItemButtonText: qsTr("Open")

	property bool myGroupsOnly: false
	onMyGroupsOnlyChanged: contractsPage.__reloadFromStart()

	// Only the contracts with this counterparty, as the page of the counterparties opens them; empty for all
	property string counterpartyId: ""
	property string counterpartyName: ""
	onCounterpartyIdChanged: contractsPage.__reloadFromStart()
	// The user asks for all the contracts again
	signal counterpartyFilterCleared()

	dataProvider: ContractListDataProvider {
		id: contractsProvider
		contractsApiClient: contractsPage.contractsApiClient
		tenantId: contractsPage.listTenantId
		myGroupsOnly: !contractsPage.canEdit || contractsPage.myGroupsOnly
		counterpartyId: contractsPage.counterpartyId
		rowBuilder: contractsPage
	}

	listOptionsComponent: contractsPage.canEdit || contractsPage.counterpartyId !== "" ? listOptionsComp : null
	Component {
		id: listOptionsComp

		Row {
			spacing: Style.marginL

			CheckBox {
				objectName: "ContractsMyGroupsFilter"
				visible: contractsPage.canEdit
				text: qsTr("My groups")
				checkState: contractsPage.myGroupsOnly ? Qt.Checked : Qt.Unchecked
				onCheckStateChanged: contractsPage.myGroupsOnly = checkState === Qt.Checked
			}

			Text {
				objectName: "ContractsCounterpartyFilter"
				anchors.verticalCenter: parent.verticalCenter
				visible: contractsPage.counterpartyId !== ""
				text: qsTr("With %1").arg(contractsPage.counterpartyName || contractsPage.counterpartyId)
				font.pixelSize: Style.fontSizeM
				color: Style.textColor
			}

			Text {
				objectName: "ContractsCounterpartyFilterClear"
				anchors.verticalCenter: parent.verticalCenter
				visible: contractsPage.counterpartyId !== ""
				text: qsTr("Show all")
				font.pixelSize: Style.fontSizeM
				color: Style.linkColor

				MouseArea {
					anchors.fill: parent
					cursorShape: Qt.PointingHandCursor
					onClicked: {
						contractsPage.counterpartyFilterCleared()
					}
				}
			}
		}
	}

	// The transport of the contracts (ContractsApiClient)
	property var contractsApiClient: null
	property string contractToOpenId: ""
	signal contractOpenHandled()

	readonly property string listTenantId: contractsPage.model && contractsPage.model.m_id ? String(contractsPage.model.m_id) : ""

	createPermissionIds: ["/OrganizationManagement/Contracts/Edit"]
	// A member reads the contracts of its groups with the organization open to it
	editPermissionIds: ["/OrganizationManagement/Contracts/View"]
	deletePermissionIds: ["/OrganizationManagement/Contracts/Edit"]

	// The product is shown only when the list has contracts of other products, read only
	property bool hasOtherProducts: false

	columnIds: ["number", "name"].concat(contractsPage.hasOtherProducts ? ["productId"] : [],
									 ["partyNames", "stateText", "answerText", "period"])
	columnNames: [qsTr("Number"), qsTr("Name")].concat(contractsPage.hasOtherProducts ? [qsTr("Product")] : [],
									 [qsTr("Parties"), qsTr("Contract state"), qsTr("My response"), qsTr("Period")])

	// The column of the product appears once a loaded portion has a contract of another product
	Connections {
		target: contractsProvider

		function onDataChanged() {
			var items = contractsProvider.items
			var hasOtherProducts = false
			for (var i = 0; i < items.length; i++) {
				if (items[i].isOfOtherProduct)
					hasOtherProducts = true
			}
			contractsPage.hasOtherProducts = hasOtherProducts
		}
	}

	onListTenantIdChanged: contractsPage.__resetList()
	onCanEditChanged: contractsPage.__resetList()
	onContractsApiClientChanged: contractsPage.__resetList()

	// Another organization or other rights: the list starts again, without the filter of the groups
	function __resetList() {
		contractsPage.hasOtherProducts = false
		if (contractsPage.myGroupsOnly) {
			contractsPage.myGroupsOnly = false
			return
		}
		contractsPage.__reloadFromStart()
	}

	// After the bindings of the provider took the new organization or filter
	function __reloadFromStart() {
		if (contractsPage.selectionManager)
			contractsPage.selectionManager.clear()
		contractsPage.scheduleRefresh()
	}

	// The loaded rows are read again and kept until the answer, so the list keeps its place
	function __reloadKept() {
		// A read from the start is on its way: it brings the rows anyway
		if (contractsPage.__refreshScheduled)
			return
		if (contractsPage.visible)
			contractsProvider.reload()
		else
			contractsPage.refresh()
	}

	function updateGui() {
		contractsPage.__reloadKept()
	}

	onContractToOpenIdChanged: contractsPage.__openRequestedContract()

	// The contract of a notification is opened by its ID, wherever it is in the list; the server decides whether
	// the user may read it
	function __openRequestedContract() {
		var contractId = contractsPage.contractToOpenId
		if (!contractsPage.visible || contractId === "" || !contractsPage.contractsApiClient || contractsPage.listTenantId === "")
			return
		contractsPage.contractsApiClient.fetchContract(contractsPage.listTenantId, contractId, function(data, errorText) {
			if (contractsPage.contractToOpenId !== contractId)
				return
			var contract = data ? data.contract : null
			contractsPage.contractOpenHandled()
			if (contract)
				contractsPage.openEdit(contractId, contract.number ? contract.number + " " + (contract.name || "") : (contract.name || qsTr("Draft")), "")
			else
				PopupManager.addInfoMessage(qsTr("This contract is no longer available to you."), true)
		})
	}

	// A draft never sent is removed, the other contracts stay in the history of the parties
	property bool __isRemoving: false

	function removeItems(ids) {
		if (!contractsPage.contractsApiClient || !contractsPage.canEdit || !contractsPage.canDelete)
			return
		for (var i = 0; i < ids.length; i++) {
			var row = contractsPage.__findItemById(ids[i])
			if (!row || row.isReadOnly || !row.isRemovable) {
				PopupManager.addInfoMessage(qsTr("Only unsent drafts from this product can be removed."), true)
				return
			}
		}
		contractsPage.__isRemoving = true
		for (var j = 0; j < ids.length; j++)
			contractsPage.contractsApiClient.runCommand("RemoveContract", contractsPage.listTenantId, ids[j], 0, "")
	}

	function openItem(itemId) {
		var item = contractsPage.__findItemById(itemId)
		if (item)
			contractsPage.openEdit(itemId, item.title, "")
	}

	// Builds the row of one contract of a page; the provider calls it for every contract it receives
	function rowOf(contract) {
		var isMember = contract.isMember === true
		var row = {}
		row.id = contract.id
		row.productId = contract.productId || ""
		row.isReadOnly = contract.isReadOnly === true
		row.isOfOtherProduct = contractsPage.canEdit && contract.isReadOnly === true
		row.isRemovable = contract.state === "Draft"
		row.isMyGroup = isMember
		row.needsMyResponse = isMember && (contract.memberState === "Pending" || contract.memberState === "Transition")
		row.answerText = ""
		if (row.needsMyResponse)
			row.answerText = qsTr("Reply needed")
		else if (isMember && contract.memberState)
			row.answerText = ContractTexts.memberStateText(contract.memberState)
		else if (isMember)
			row.answerText = qsTr("Not required")
		row.number = contract.number || qsTr("Draft")
		row.name = contract.name || ""
		row.title = contract.number ? contract.number + " " + (contract.name || "") : (contract.name || qsTr("Draft"))
		row.partyNames = (contract.partyNames || []).join(", ")
		row.stateText = ContractTexts.contractStateText(contract.state)
		if (contract.isMyTurnToSign)
			row.stateText = row.stateText + " · " + qsTr("your signature is awaited")
		else if (contract.partyState === "Reviewing" && contract.initiatorTenantId !== contractsPage.listTenantId
				 && (contract.state === "Negotiation" || contract.state === "Signing"))
			row.stateText = row.stateText + " · " + qsTr("your answer is awaited")
		if (contract.isTerminating)
			row.stateText = row.stateText + " · " + qsTr("terminating")
		else if (contract.isExpiring)
			row.stateText = row.stateText + " · " + qsTr("expiring")
		// A closed contract shows the day it ended
		row.period = ContractTexts.periodText(contract.effectiveStart, contract.effectiveStart ? (contract.endedAt || contract.periodEnd) : contract.periodEnd)
		return row
	}

	Connections {
		target: contractsPage.contractsApiClient

		function onCommandSucceeded(command, contractId, revision) {
			if (command === "RemoveContract")
				contractsPage.__isRemoving = false
			contractsPage.__reloadKept()
		}

		// The card shows its own errors, the page those of removing from the list
		function onCommandFailed(command, errorMessage) {
			if (command === "RemoveContract" && contractsPage.__isRemoving) {
				contractsPage.__isRemoving = false
				PopupManager.addErrorMessage(errorMessage, true)
			}
		}

		// A contract changed, or the connection came back (empty ID): the loaded rows are read again
		function onContractNotified(contractId, tenantId) {
			if (tenantId !== "" && tenantId !== contractsPage.listTenantId)
				return
			contractsPage.__reloadKept()
		}
	}

	// A change seen while hidden left a refresh pending, which the page runs when it is shown
	onVisibleChanged: {
		if (contractsPage.visible)
			contractsPage.__openRequestedContract()
	}

	editorDialogComponent: Component {
		ContractDialog {
			tenantId: contractsPage.listTenantId
			tenantName: contractsPage.model && contractsPage.model.m_name ? String(contractsPage.model.m_name) : ""
			contractsApiClient: contractsPage.contractsApiClient
			tenantApiClient: contractsPage.apiClient
			stateManager: contractsPage.stateManager
		}
	}
}
