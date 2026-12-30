// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12

/**
 * UserConnectionsApiClient
 *
 * Abstract contract (interface) for the connections of the users to the organizations: a connected user is a contact
 * of the organization, who may be added to its contracts with people. A connection gives no access.
 *
 * Every function answers once by its callback: the data as plain JS objects with the field names of the API, or null
 * with the error text. A connection is {tenantId, tenantName, userId, userName, channel, connectedAt, isRemovable}
 * (channel "Code", "Directory", "Invitation", "Contract" or "Creation"; the connection to the creator is not removable).
 * A request is {id, tenantId, tenantName, userId, userName, direction ("UserAsks" or "OrganizationInvites"), channel,
 * message, status, createdAt, respondedAt}; an invitation not accepted gives no userId and names its identifier.
 *
 * A concrete implementation (e.g. GqlBasedUserConnectionsApiClient) provides the transport.
 *
 * This file MUST NOT import imtguigql or any SDL module.
 */
QtObject {
	id: root

	// --- The signed in user, from wherever it works ---
	// A page of its organizations; the request has text, offset and count (0: the count only).
	// The callback gets {connections, totalCount}.
	function fetchMyConnections(request, callback) {
		callback(null, qsTr("Could not load your organizations"))
	}
	// A page of the pending requests it sent and the invitations it got; the callback gets {requests, totalCount}.
	function fetchMyConnectionRequests(request, callback) {
		callback(null, qsTr("Could not load your connection requests"))
	}
	// Ask an organization by its connection code, or one listed in the directory; the callback gets {requestId}.
	function requestConnection(connectionCode, tenantId, message, callback) {
		callback(null, qsTr("Could not send the connection request"))
	}
	function cancelMyConnectionRequest(requestId, callback) {
		callback(null, qsTr("Could not cancel the connection request"))
	}
	function answerConnectionInvitation(requestId, isAccepted, callback) {
		callback(null, qsTr("Could not answer the invitation"))
	}
	function removeMyConnection(tenantId, callback) {
		callback(null, qsTr("Could not remove the connection"))
	}

	// --- An organization ---
	// A page of the users connected to it, by name; the callback gets {connections, totalCount}.
	function fetchUserConnections(tenantId, request, callback) {
		callback(null, qsTr("Could not load the connected users"))
	}
	// A page of the pending requests of the users and of the invitations it sent; the callback gets {requests, totalCount}.
	function fetchUserConnectionRequests(tenantId, request, callback) {
		callback(null, qsTr("Could not load the connection requests"))
	}
	// Invite a user by its login or e-mail: the answer is the same whether a user has it or not.
	// The callback gets {requestId}, empty when an invitation of the user is pending already.
	function inviteUserConnection(tenantId, identifier, message, callback) {
		callback(null, qsTr("Could not send the invitation"))
	}
	function answerUserConnectionRequest(tenantId, requestId, isApproved, callback) {
		callback(null, qsTr("Could not answer the connection request"))
	}
	function cancelUserConnectionInvitation(tenantId, requestId, callback) {
		callback(null, qsTr("Could not cancel the invitation"))
	}
	function removeUserConnection(tenantId, userId, callback) {
		callback(null, qsTr("Could not remove the connection"))
	}
}
