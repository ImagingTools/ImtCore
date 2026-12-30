// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcolgui 1.0

/**
 * ContractAudienceCandidateDataProvider
 *
 * The users an organization may put into the list of its contract, a portion at a time: the server searches its members
 * and the users connected to it (created by it, or connected by an invitation or a code) by name, leaves out the ones the list has, counts them and cuts the portion, so an
 * organization with many users is never read whole. A row has id, title (the name, marked for a connected user who is no
 * member), userId, userName and isMember.
 */
FilterableSelectDataProvider {
	id: root

	// ContractsApiClient
	property var contractsApiClient: null
	property string tenantId: ""
	property string contractId: ""

	// The users the search finds, of every portion
	readonly property int totalCount: root.__totalCount

	property int __totalCount: 0

	pageSize: 20
	// Several users are ticked and added together: a pick does not replace the former one or close the list
	multiSelect: true

	function executeRequest(requestId, count, offset, filter) {
		if (!root.contractsApiClient || root.tenantId === "" || root.contractId === "") {
			root.__totalCount = 0
			root.onRequestSuccess(requestId, [])
			return
		}

		var request = {"text": filter || "", "offset": offset, "count": count}
		root.contractsApiClient.fetchContractAudienceCandidates(root.tenantId, root.contractId, request, function(data, errorText) {
			if (!data) {
				root.onRequestError(requestId, errorText || qsTr("Could not load the users"), "READ_FAILED")
				return
			}

			// The answer of an outdated request is dropped by onRequestSuccess, its count here
			if (requestId !== root.__internal.requestId)
				return

			var rows = []
			for (var i = 0; i < data.candidates.length; i++) {
				var candidate = data.candidates[i]
				var name = candidate.userName || candidate.userId
				rows.push({"id": candidate.userId, "title": candidate.isMember === true ? name : qsTr("%1 (connected user)").arg(name),
					"userId": candidate.userId, "userName": name, "isMember": candidate.isMember === true})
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
