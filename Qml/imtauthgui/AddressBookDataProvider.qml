// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcolgui 1.0

/**
 * AddressBookDataProvider
 *
 * The address book of an organization a portion at a time, for SimpleCollectionPage: the server puts the requests
 * waiting for an answer first, then the requests sent, then the partners, searches them by the name of the other
 * organization, counts and cuts the portion, so a big address book is never read whole. The rows are made by the page
 * (rowBuilder.rowOf).
 */
FilterableSelectDataProvider {
	id: root

	// TenantManagementApiClient
	property var apiClient: null
	property string tenantId: ""
	// The object making a row of an entry: rowOf(entry)
	property var rowBuilder: null

	// The rows the search finds, of every portion
	readonly property int totalCount: root.__totalCount
	// The requests waiting for an answer of the organization, whatever the search
	readonly property int incomingRequestCount: root.__incomingRequestCount

	property int __totalCount: 0
	property int __incomingRequestCount: 0

	pageSize: 50

	function executeRequest(requestId, count, offset, filter) {
		if (!root.apiClient || root.tenantId === "") {
			root.__totalCount = 0
			root.__incomingRequestCount = 0
			root.onRequestSuccess(requestId, [])
			return
		}

		var request = {"text": filter || "", "partnerIds": [], "offset": offset, "count": count}
		root.apiClient.fetchAddressBookPage(root.tenantId, request, function(data, errorText) {
			if (!data) {
				root.onRequestError(requestId, errorText || qsTr("Could not load the address book"), "READ_FAILED")
				return
			}

			// The answer of an outdated request is dropped by onRequestSuccess, its counts here
			if (requestId !== root.__internal.requestId)
				return

			var rows = []
			for (var i = 0; i < data.entries.length; i++)
				rows.push(root.rowBuilder ? root.rowBuilder.rowOf(data.entries[i]) : data.entries[i])
			root.__totalCount = data.totalCount
			root.__incomingRequestCount = data.incomingRequestCount
			root.onRequestSuccess(requestId, rows)
		})
	}

	// The list has no preselection to resolve
	function executeFetchByIds(requestId, ids) {
		root.onFetchByIdsSuccess(requestId, [])
	}
}
