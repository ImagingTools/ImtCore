// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12

/**
 * DocumentSharesApiClient
 *
 * Abstract contract (interface) for the documents the organizations share with each other under their contracts.
 *
 * Every request has a callback of its own: two requests sent one after another never answer for each other.
 * The data reach the views as plain JS objects with the field names of the API, so the views depend on no transport
 * and no SDL module. A concrete implementation (e.g. GqlBasedDocumentSharesApiClient) provides the transport.
 *
 * This file MUST NOT import imtguigql or any SDL module.
 */
QtObject {
	id: root

	// The choice of the groups of the organization that see the received documents: an element view with items
	// ([{id, name}]) the page sets and reads, and the signal selectionChanged()
	property Component groupsSelectorComp: null

	// A portion of the shares the organization received ("Incoming") or gave ("Outgoing"), of one contract or of all
	// (empty contractId), searched and counted by the server. The request has text, offset and count; the callback gets
	// {shares, totalCount} or null with the error text. A share has id, objectId, objectName, collectionId, contractId,
	// contractNumber, contractName, ownerTenantName, targetTenantName, accessLevel, status, isEffective, validUntil,
	// distributionMode and targetGroupIds.
	function fetchSharePage(direction, contractId, request, callback) {
		callback(null, qsTr("Could not load the documents"))
	}

	// The changes: the callback gets the error text, empty when the change was made
	function updateShares(shareIds, accessLevel, validUntil, message, callback) {
		callback(qsTr("The documents could not be changed"))
	}

	// "Active" or "Declined"
	function setSharesStatus(shareIds, status, callback) {
		callback(qsTr("The documents could not be changed"))
	}

	function removeShares(shareIds, callback) {
		callback(qsTr("The shares could not be revoked"))
	}

	// Who of the receiving organization sees the documents: Undistributed, AllMembers, Groups or ContractDefault
	function setShareDistribution(shareIds, distributionMode, groupIds, callback) {
		callback(qsTr("The documents could not be changed"))
	}

	// The same decision for every document received under a contract
	function setContractDistribution(tenantId, contractId, distributionMode, groupIds, callback) {
		callback(qsTr("The decision could not be stored"))
	}

	// The type of a document, for the path of its editor; the callback gets the type ID or an empty one with the error text
	function fetchObjectTypeId(collectionId, objectId, callback) {
		callback("", qsTr("The document could not be opened"))
	}
}
