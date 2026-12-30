// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcolgui 1.0

/**
 * ContractPartyCandidateDataProvider
 *
 * The organizations an organization may invite to a contract, a portion at a time: the server searches the active
 * organizations of its address book and the parties of its concluded contracts by name, counts them and cuts the
 * portion, so an organization with many partners is never read whole. A row has id, title and name (the name of the
 * organization), tenantId, tenantName and channel ("AddressBook" or "CoParty").
 */
FilterableSelectDataProvider {
	id: root

	// ContractsApiClient
	property var contractsApiClient: null
	property string tenantId: ""
	// The organizations not to offer: the parties already chosen
	property var excludedTenantIds: []

	// The organizations the search finds, of every portion
	readonly property int totalCount: root.__totalCount

	property int __totalCount: 0

	pageSize: 20

	function executeRequest(requestId, count, offset, filter) {
		if (!root.contractsApiClient || root.tenantId === "") {
			root.__totalCount = 0
			root.onRequestSuccess(requestId, [])
			return
		}

		var request = {"text": filter || "", "excludedTenantIds": root.excludedTenantIds, "offset": offset, "count": count}
		root.contractsApiClient.fetchPartyCandidatePage(root.tenantId, request, function(data, errorText) {
			if (!data) {
				root.onRequestError(requestId, errorText || qsTr("Could not load the organizations"), "READ_FAILED")
				return
			}

			// The answer of an outdated request is dropped by onRequestSuccess, its count here
			if (requestId !== root.__internal.requestId)
				return

			var rows = []
			for (var i = 0; i < data.candidates.length; i++) {
				var candidate = data.candidates[i]
				rows.push({"id": candidate.tenantId, "title": candidate.tenantName, "name": candidate.tenantName, "tenantId": candidate.tenantId,
					"tenantName": candidate.tenantName, "channel": candidate.channel})
			}
			root.__totalCount = data.totalCount
			root.onRequestSuccess(requestId, rows)
		})
	}

	// The choice has no preselection to resolve
	function executeFetchByIds(requestId, ids) {
		root.onFetchByIdsSuccess(requestId, [])
	}
}
