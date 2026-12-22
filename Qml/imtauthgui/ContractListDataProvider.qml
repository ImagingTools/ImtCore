// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcolgui 1.0

/**
 * ContractListDataProvider
 *
 * The contracts of an organization a portion at a time, for SimpleCollectionPage: the server selects them by the text
 * and by the groups of the user, counts them and cuts the portion, so a list of an organization with many contracts
 * is never loaded whole. The rows are made by the page (rowBuilder.rowOf). With mine it reads the contracts of the
 * signed in user from every organization instead.
 */
FilterableSelectDataProvider {
	id: root

	// ContractsApiClient
	property var contractsApiClient: null
	property string tenantId: ""
	// Only the contracts binding a group of the user
	property bool myGroupsOnly: false
	// Without the drafts never sent
	property bool sentOnly: false
	// Without this contract
	property string excludedContractId: ""
	// Only the contracts with this party
	property string counterpartyId: ""
	// The object making a row of a contract: rowOf(contract)
	property var rowBuilder: null
	// The contracts of the signed in user from every organization (fetchMyContracts) instead of those of tenantId
	property bool mine: false
	// Of mine: the answer of the user (ContractMemberState); empty for every answer
	property string answerState: ""

	// The contracts the filter selects, of every portion
	readonly property int totalCount: root.__totalCount
	// Of mine: the contracts in force the user did not answer, whatever the filter
	readonly property int unansweredCount: root.__unansweredCount

	property int __totalCount: 0
	property int __unansweredCount: 0

	pageSize: 50

	function executeRequest(requestId, count, offset, filter) {
		if (!root.contractsApiClient || (!root.mine && root.tenantId === "")) {
			root.__totalCount = 0
			root.onRequestSuccess(requestId, [])
			return
		}

		if (root.mine) {
			root.__executeMine(requestId, count, offset, filter)
			return
		}

		var request = {"text": filter || "", "myGroupsOnly": root.myGroupsOnly, "sentOnly": root.sentOnly,
			"excludedContractId": root.excludedContractId, "counterpartyId": root.counterpartyId, "offset": offset, "count": count}
		root.contractsApiClient.fetchContractPage(root.tenantId, request, function(data, errorText) {
			if (!data) {
				root.onRequestError(requestId, errorText || qsTr("Could not load contracts"), "READ_FAILED")
				return
			}

			// The answer of an outdated request is dropped by onRequestSuccess, its count here
			if (requestId !== root.__internal.requestId)
				return

			var rows = []
			for (var i = 0; i < data.contracts.length; i++)
				rows.push(root.rowBuilder ? root.rowBuilder.rowOf(data.contracts[i]) : data.contracts[i])
			root.__totalCount = data.totalCount
			root.onRequestSuccess(requestId, rows)
		})
	}

	function __executeMine(requestId, count, offset, filter) {
		var request = {"text": filter || "", "state": root.answerState, "offset": offset, "count": count}
		root.contractsApiClient.fetchMyContracts(request, function(data, errorText) {
			if (!data) {
				root.onRequestError(requestId, errorText || qsTr("Could not load your contracts"), "READ_FAILED")
				return
			}

			if (requestId !== root.__internal.requestId)
				return

			var rows = []
			for (var i = 0; i < data.contracts.length; i++)
				rows.push(root.rowBuilder ? root.rowBuilder.rowOf(data.contracts[i]) : data.contracts[i])
			root.__totalCount = data.totalCount
			root.__unansweredCount = data.unansweredCount
			root.onRequestSuccess(requestId, rows)
		})
	}

	// The list has no preselection to resolve
	function executeFetchByIds(requestId, ids) {
		root.onFetchByIdsSuccess(requestId, [])
	}
}
