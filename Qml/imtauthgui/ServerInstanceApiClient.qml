// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12

/**
 * ServerInstanceApiClient
 *
 * Abstract contract for the servers of products that registered themselves at this server.
 * This file MUST NOT import imtguigql or any SDL module.
 */
QtObject {
	// The client product whose servers are listed; all servers when empty
	property string clientProductId: ""

	// Model of the servers; each item has m_id, m_productId, m_clientProductId, m_instanceName, m_productName,
	// m_productVersion, m_hostName, m_lastHostName, m_status, m_verificationCode, m_scopes, m_lastSeenAt, m_tokenLastUsedAt
	property var instances: null

	// This server, which issues the tokens for itself: {groups},
	// groups as PermissionsTableView.rebuildFromFlatArray takes them; null until it is read.
	property var productServer: null

	signal operationFailed(string message)

	function requestInstances() {}
	function requestProductServer() {}
	// The server gets its token at its next request
	function authorizeInstance(instanceId, scopes) {}
	function updateInstanceScopes(instanceId, scopes) {}
	function rejectInstance(instanceId) {}
	// The server registers anew as pending
	function removeInstance(instanceId) {}
}
