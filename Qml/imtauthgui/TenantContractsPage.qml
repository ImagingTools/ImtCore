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
 * One list for the organization and the user's own group contracts. The server still authorizes each list separately.
 * The organization state and the user's own answer are independent, even when both lists contain the same contract.
 */
SimpleCollectionPage {
	id: contractsPage

	entityName: qsTr("Contract")
	entityNamePlural: qsTr("Contracts")
	createButtonText: qsTr("+ New contract")
	descriptionText: contractsPage.canEdit
		? qsTr("Contracts with partner organizations and internal groups. My groups shows the contracts that apply to you personally.")
		: qsTr("Contracts that apply to your groups. If an active contract requires your acceptance, you receive its permissions only after you accept.")
	emptyText: !contractsPage.canEdit || contractsPage.myGroupsOnly ? qsTr("No contract applies to your groups") : qsTr("No contracts")
	showCreateButton: contractsPage.canEdit
	canOpenItems: true
	useOpenItemForButton: true
	openItemButtonText: qsTr("Open")
	listLoading: contractsPage.__loading
	listError: contractsPage.__loadError

	property bool myGroupsOnly: false
	onMyGroupsOnlyChanged: {
		if (contractsPage.selectionManager)
			contractsPage.selectionManager.clear()
	}

	listOptionsComponent: contractsPage.canEdit ? myGroupsFilterComponent : null
	Component {
		id: myGroupsFilterComponent
		CheckBox {
			objectName: "ContractsMyGroupsFilter"
			text: qsTr("My groups")
			checkState: contractsPage.myGroupsOnly ? Qt.Checked : Qt.Unchecked
			onCheckStateChanged: contractsPage.myGroupsOnly = checkState === Qt.Checked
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

	listModel: contractsPage.canEdit && contractsPage.myGroupsOnly
		? contractsPage.__rows.filter(function(row) { return row.isMyGroup })
		: contractsPage.__rows

	property var __rows: []
	property int __loadGeneration: 0
	property bool __loading: false
	property bool __resyncAfterReconnect: false
	property string __loadError: ""

	onListTenantIdChanged: contractsPage.__resetList()
	onCanEditChanged: contractsPage.__resetList()
	onContractsApiClientChanged: contractsPage.__resetList()

	function __resetList() {
		contractsPage.__resyncAfterReconnect = false
		refreshTimer.stop()
		contractsPage.__loadGeneration++
		contractsPage.__rows = []
		contractsPage.__loadError = ""
		contractsPage.__loading = false
		contractsPage.hasOtherProducts = false
		contractsPage.myGroupsOnly = false
		if (contractsPage.selectionManager)
			contractsPage.selectionManager.clear()
		contractsPage.refresh()
	}

	function updateGui() {
		contractsPage.refresh()
	}

	function refresh() {
		if (contractsPage.contractsApiClient && contractsPage.listTenantId !== ""){
			refreshTimer.interval = 50
			refreshTimer.restart()
		}
	}

	onContractToOpenIdChanged: {
		if (contractsPage.visible && contractsPage.contractToOpenId !== "")
			contractsPage.refresh()
	}

	Timer {
		id: refreshTimer
		interval: 50
		repeat: false

		onTriggered: {
			if (!contractsPage.contractsApiClient || contractsPage.listTenantId === "")
				return
			if (contractsPage.__resyncAfterReconnect){
				if (!contractsPage.visible)
					return
				const isFollowUp = interval !== 50
				interval = isFollowUp ? 15000 : 1000
				start()
				if (isFollowUp && contractsPage.__loading)
					return
			}
			contractsPage.__loadList()
		}
	}

	Component.onCompleted: {
		contractsPage.refresh()
	}

	function __loadList() {
		var generation = ++contractsPage.__loadGeneration
		var tenantId = contractsPage.listTenantId
		var client = contractsPage.contractsApiClient
		var readOrganization = contractsPage.canEdit
		var outstanding = readOrganization ? 2 : 1
		var organization = []
		var member = []
		var errors = []
		contractsPage.__loadError = ""
		contractsPage.__loading = true

		function received(membersOnly, data, errorText) {
			if (!contractsPage || contractsPage.__loadGeneration !== generation)
				return
			if (errorText)
				errors.push(errorText)
			if (membersOnly)
				member = data || []
			else
				organization = data || []
			if (--outstanding !== 0)
				return
			contractsPage.__loading = false
			contractsPage.__loadError = errors.length > 0 ? qsTr("Could not load all contracts. Please try again.") : ""
			contractsPage.__showContracts(organization, member)
		}

		if (readOrganization)
			client.fetchContractList(tenantId, false, function(data, errorText) { received(false, data, errorText) })
		client.fetchContractList(tenantId, true, function(data, errorText) { received(true, data, errorText) })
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

	function __rowOf(contract, member, fromOrganization) {
		var row = {}
		row.id = contract.id
		row.productId = contract.productId || ""
		row.isReadOnly = !fromOrganization || contract.isReadOnly === true
		row.isRemovable = contract.state === "Draft"
		row.isMyGroup = !!member
		row.needsMyResponse = !!member && (member.memberState === "Pending" || member.memberState === "Transition")
		row.answerText = member
			? (row.needsMyResponse ? qsTr("Reply needed")
				: (member.memberState ? ContractTexts.memberStateText(member.memberState) : qsTr("Not required")))
			: ""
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
		row.isWaiting = contract.isMyTurnToSign === true || contract.isChangesRequested === true
		return row
	}

	function __showContracts(organization, member) {
		var memberById = Object.create(null)
		for (var i = 0; i < member.length; i++)
			memberById[member[i].id] = member[i]

		var needsResponse = []
		var waiting = []
		var others = []
		var hasOtherProducts = false
		var seen = Object.create(null)
		var combined = organization.concat(member)
		for (var j = 0; j < combined.length; j++) {
			var contract = combined[j]
			if (seen[contract.id])
				continue
			seen[contract.id] = true
			var fromOrganization = j < organization.length
			var row = contractsPage.__rowOf(contract, memberById[contract.id], fromOrganization)
			if (fromOrganization && contract.isReadOnly === true)
				hasOtherProducts = true
			if (row.needsMyResponse)
				needsResponse.push(row)
			else if (row.isWaiting)
				waiting.push(row)
			else
				others.push(row)
		}

		contractsPage.hasOtherProducts = hasOtherProducts
		contractsPage.__rows = needsResponse.concat(waiting, others)
		// Notifications bypass the UI filters, not the server's list visibility.
		if (contractsPage.visible && contractsPage.contractToOpenId !== "") {
			var contractId = contractsPage.contractToOpenId
			for (var k = 0; k < contractsPage.__rows.length; k++) {
				var item = contractsPage.__rows[k]
				if (item.id === contractId) {
					contractsPage.contractOpenHandled()
					contractsPage.openEdit(contractId, item.title, "")
					return
				}
			}
			if (contractsPage.__loadError === "") {
				contractsPage.contractOpenHandled()
				PopupManager.addInfoMessage(qsTr("This contract is no longer available to you."), true)
			}
		}
	}

	Connections {
		target: contractsPage.contractsApiClient

		function onCommandSucceeded(command, contractId, revision) {
			if (command === "RemoveContract")
				contractsPage.__isRemoving = false
			contractsPage.refresh()
		}

		// The card shows its own errors, the page those of removing from the list
		function onCommandFailed(command, errorMessage) {
			if (command === "RemoveContract" && contractsPage.__isRemoving) {
				contractsPage.__isRemoving = false
				PopupManager.addErrorMessage(errorMessage, true)
			}
		}

		function onContractNotified(contractId, tenantId) {
			if (tenantId !== "" && tenantId !== contractsPage.listTenantId)
				return
			// The empty invalidation comes from the existing reconnect refresh signal.
			contractsPage.__resyncAfterReconnect = contractId === ""
			if (contractsPage.visible)
				contractsPage.refresh()
		}
	}

	onVisibleChanged: {
		if (contractsPage.visible)
			contractsPage.refresh()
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
