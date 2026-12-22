// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12

/**
 * ContractProposalsApiClient
 *
 * Abstract contract (interface) for the contracts the users propose to the organizations. A user proposes a contract
 * to an organization it is connected to or works in; the organization accepts it, which makes a draft of a contract
 * with people with the user in its list, or declines it; the user may take a pending one back. A proposal gives nothing.
 *
 * Every function answers once by its callback: the data as plain JS objects with the field names of the API, or null
 * with the error text. A proposal is {id, tenantId, tenantName, userId, userName, name, terms, message, status,
 * contractId, reason, createdAt, respondedAt}; status is "Pending", "Accepted", "Declined" or "Withdrawn". A list
 * carries no terms: they come with one proposal.
 *
 * A concrete implementation (e.g. GqlBasedContractProposalsApiClient) provides the transport.
 *
 * This file MUST NOT import imtguigql or any SDL module.
 */
QtObject {
	id: root

	// --- The signed in user, from wherever it works ---
	// A page of its proposals, the pending ones first; the request has text, pendingOnly, offset and count
	// (0: the count only). The callback gets {proposals, totalCount}.
	function fetchMyProposals(request, callback) {
		callback(null, qsTr("Could not load your proposals"))
	}
	// The callback gets {proposalId}.
	function proposeContract(tenantId, name, terms, message, callback) {
		callback(null, qsTr("Could not send the proposal"))
	}
	function withdrawProposal(proposalId, callback) {
		callback(null, qsTr("Could not withdraw the proposal"))
	}

	// One proposal with its terms: of the user, or of the organization when tenantId is given.
	// The callback gets {proposal}.
	function fetchProposal(proposalId, tenantId, callback) {
		callback(null, qsTr("Could not load the proposal"))
	}

	// --- An organization ---
	// A page of the proposals it got, the pending ones first; the callback gets {proposals, totalCount}.
	function fetchOrganizationProposals(tenantId, request, callback) {
		callback(null, qsTr("Could not load the proposals"))
	}
	// Make a draft of the proposal; the callback gets {contractId}.
	function acceptProposal(tenantId, proposalId, callback) {
		callback(null, qsTr("Could not accept the proposal"))
	}
	function declineProposal(tenantId, proposalId, reason, callback) {
		callback(null, qsTr("Could not decline the proposal"))
	}
}
