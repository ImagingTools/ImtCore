// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcolgui 1.0

/**
 * CounterpartyListDataProvider
 *
 * The counterparties of an organization a portion at a time, for SimpleCollectionPage: the server groups the other
 * parties of its contracts, searches them by name, counts and cuts the portion, so an organization with many partners
 * never loads them whole. The rows are made by the page (rowBuilder.rowOf).
 */
FilterableSelectDataProvider {
	id: root

	// ContractsApiClient
	property var contractsApiClient: null
	property string tenantId: ""
	// Only the ones with a contract signed or in force
	property bool activeOnly: false
	// The object making a row of a counterparty: rowOf(counterparty)
	property var rowBuilder: null

	// The counterparties the filter selects, of every portion
	readonly property int totalCount: root.__totalCount

	property int __totalCount: 0

	pageSize: 50

	function executeRequest(requestId, count, offset, filter) {
		if (!root.contractsApiClient || root.tenantId === "") {
			root.__totalCount = 0
			root.onRequestSuccess(requestId, [])
			return
		}

		var request = {"text": filter || "", "activeOnly": root.activeOnly, "offset": offset, "count": count}
		root.contractsApiClient.fetchCounterpartyPage(root.tenantId, request, function(data, errorText) {
			if (!data) {
				root.onRequestError(requestId, errorText || qsTr("Could not load the counterparties"), "READ_FAILED")
				return
			}

			// The answer of an outdated request is dropped by onRequestSuccess, its count here
			if (requestId !== root.__internal.requestId)
				return

			var rows = []
			for (var i = 0; i < data.counterparties.length; i++)
				rows.push(root.rowBuilder ? root.rowBuilder.rowOf(data.counterparties[i]) : data.counterparties[i])
			root.__totalCount = data.totalCount
			root.onRequestSuccess(requestId, rows)
		})
	}

	// The list has no preselection to resolve
	function executeFetchByIds(requestId, ids) {
		root.onFetchByIdsSuccess(requestId, [])
	}
}
