// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcolgui 1.0

/**
 * OrganizationMemberDataProvider
 *
 * The people of an organization, a portion at a time: the server searches the pending invitations and the members by
 * name, counts them and cuts the portion, so an organization with many members is never read whole. The invitations
 * come first, the external users (created by the organization, no members of it) last. A row has id (the user, or "inv_"
 * and the invitation), title and name (the name of the user), kind ("invitation", "member" or "external"), userId and
 * sourceData: {id, name, organizationPermissions} of a member or an external user, {id, userId,
 * userName, invitedByUserId, invitedByName, createdAt, expiresAt, status} of an invitation.
 */
FilterableSelectDataProvider {
	id: root

	// TenantManagementApiClient
	property var apiClient: null
	property string tenantId: ""
	// Only the members, without the pending invitations and the external users
	property bool membersOnly: false

	// The people the search finds, of every portion
	readonly property int totalCount: root.__totalCount

	property int __totalCount: 0

	pageSize: 50

	function __rows(data) {
		var rows = []
		for (var i = 0; i < data.rows.length; i++) {
			var row = data.rows[i]
			var userId = row.userId || ""
			var name = row.userName || userId
			if (row.kind === "Invitation") {
				rows.push({"id": "inv_" + (row.invitationId || ""), "title": name, "name": name, "kind": "invitation", "userId": userId,
					"sourceData": {"id": row.invitationId || "", "userId": userId, "userName": name, "invitedByUserId": row.invitedByUserId || "",
						"invitedByName": row.invitedByName || row.invitedByUserId || "", "createdAt": row.createdAt || "",
						"expiresAt": row.expiresAt || "", "status": "Pending"}})
			}
			else {
				rows.push({"id": userId, "title": name, "name": name, "kind": row.kind === "External" ? "external" : "member", "userId": userId,
					"sourceData": {"id": userId, "name": name, "organizationPermissions": row.organizationPermissions || []}})
			}
		}
		return rows
	}

	function executeRequest(requestId, count, offset, filter) {
		if (!root.apiClient || root.tenantId === "") {
			root.__totalCount = 0
			root.onRequestSuccess(requestId, [])
			return
		}

		var request = {"text": filter || "", "membersOnly": root.membersOnly, "userIds": [], "offset": offset, "count": count}
		root.apiClient.fetchOrganizationMemberPage(root.tenantId, request, function(data, errorText) {
			if (!data) {
				root.onRequestError(requestId, errorText || qsTr("Could not load the members"), "READ_FAILED")
				return
			}

			// The answer of an outdated request is dropped by onRequestSuccess, its count here
			if (requestId !== root.__internal.requestId)
				return

			root.__totalCount = data.totalCount
			root.onRequestSuccess(requestId, root.__rows(data))
		})
	}

	// The names of the chosen people, read by their IDs
	function executeFetchByIds(requestId, ids) {
		var userIds = []
		for (var i = 0; i < ids.length; i++) {
			if (String(ids[i]).indexOf("inv_") !== 0)
				userIds.push(ids[i])
		}
		if (!root.apiClient || root.tenantId === "" || userIds.length === 0) {
			root.onFetchByIdsSuccess(requestId, [])
			return
		}

		var request = {"text": "", "membersOnly": root.membersOnly, "userIds": userIds, "offset": 0, "count": userIds.length}
		root.apiClient.fetchOrganizationMemberPage(root.tenantId, request, function(data, errorText) {
			if (!data) {
				root.onFetchByIdsError(requestId, errorText || qsTr("Could not load the members"))
				return
			}

			root.onFetchByIdsSuccess(requestId, root.__rows(data))
		})
	}

	// Another organization: the list that was read is read again for it
	onTenantIdChanged: {
		if (root.__internal.requestId > 0)
			root.fetch(root.__internal.currentFilter)
	}
}
