// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12

/**
 * ContractsApiClient
 *
 * Abstract contract (interface) for the contracts of the organizations, the catalogs of party roles
 * and contract types, and the directory of the organizations.
 *
 * The data reach the views as plain JS objects with the field names of the API
 * (e.g. contract.parties[i].tenantName), so the views depend on no transport and no SDL module.
 *
 * A concrete implementation (e.g. GqlBasedContractsApiClient) provides the transport.
 *
 * This file MUST NOT import imtguigql or any SDL module.
 */
QtObject {
	id: root

	// --- Contracts ---
	// A command on a contract succeeded: its name is the one of the API, e.g. "SubmitContract"
	signal commandSucceeded(string command, string contractId, int revision)
	signal commandFailed(string command, string errorMessage)
	// A contract the organization takes part in changed, whoever changed it
	// A contract changed; the user who changed it, empty when unknown
	signal contractNotified(string contractId, string tenantId, string sourceUserId, string sourceUserName)
	// The signed in user answered one of its contracts (answerMyContract): its accepted contract gives it the organization
	// of the contract as a space, a refusal takes it
	signal myContractAnswered(string contractId, bool isAccepted)

	// --- The users of the groups of an internal contract ---
	// The internal contracts binding the groups of the user, as list items with memberState
	property var memberContracts: []

	signal memberContractsReceived()

	// --- The permissions given to many parties ---
	property var allocationTargets: []
	// The parties that match the filter, and the ones of them without the template
	property int allocationTargetsTotalCount: 0
	property int allocationTargetsNotGivenCount: 0

	signal allocationTargetsReceived()
	signal permissionsGivenToMany(var results)

	// --- Catalogs ---
	property var partyRoles: []
	property var contractTypes: []
	// The last saved role: the permissions given by its template that followed it, {changedAllocationCount, failedAllocationMessages}
	property var templateSyncResult: null

	// The roles of the organization the template of a role of the parties may give:
	// [{roleId, name, description, permissionIds, excludedPermissionIds}], excludedPermissionIds the ones it may not give
	property var grantableRoles: []

	signal partyRolesReceived()
	signal grantableRolesReceived()
	// The roles of the organization could not be read; the message may be empty
	signal grantableRolesFailed(string message)
	signal contractTypesReceived()
	signal catalogItemSaved(string catalog, string itemId)
	// The command on a catalog sent with this requestId is over: itemId of the saved item, or "" with the error text.
	// The signals above tell of every command; an editor follows its own one, as another may be on its way
	signal catalogRequestFinished(int requestId, string itemId, string errorMessage)

	property int __lastRequestId: 0

	// A number for a command on a catalog, never 0. It is taken and kept before sending: a command may fail at once
	function nextRequestId() {
		root.__lastRequestId++
		return root.__lastRequestId
	}

	// --- Directory ---
	property var directoryProfile: null

	signal directoryProfileReceived()
	// The profile could not be read; directoryProfile keeps the one before
	signal directoryProfileReadFailed(string message)
	signal directoryProfileSaved()

	// --- Commands of the card of a contract: a CommandsController component of the type "Contract" ---
	property Component contractCommandsControllerComp: null
	// The search of the directory, a data provider of a SimpleCollectionPage (FilterableSelectDataProvider):
	// an item has id, title, industry, country, offeredRoles, description, website, acceptsInvitationsFromUnknown
	property QtObject directoryDataProvider: null

	// --- Generic error ---
	signal requestFailed(string message)

	// --- Contracts ---
	// A page of the contracts the user sees in the organization, chosen, counted and cut by the server. The request has
	// text, myGroupsOnly, sentOnly, excludedContractId, counterpartyId, offset and count; the callback gets {contracts, totalCount} or null with the error text.
	// The callback belongs to one page and one request, rather than a shared last response.
	function fetchContractPage(tenantId, request, callback) {
		callback(null, qsTr("Could not load contracts"))
	}
	// The groups of the organization receiving the permissions of its partners, without its contracts: the callback
	// gets the list of the group IDs or null with the error text
	function fetchReceivedGroups(tenantId, callback) {
		callback(null, qsTr("Could not load the groups"))
	}
	function fetchContract(tenantId, contractId, callback) { callback(null, qsTr("Could not load contract")) }
	// A page of the journal of a contract, the newest records first. The request has eventTypes (empty for all), offset and
	// count; the callback gets {events, totalCount}, or null with the error text.
	function fetchEvents(tenantId, contractId, request, callback) { callback(null, qsTr("Could not load contract journal")) }
	// A page of the organizations that can be added to a contract: the active ones of the address book and the parties
	// of the concluded contracts, searched by name, counted and cut by the server. The request has text,
	// excludedTenantIds, offset and count (0 for the count only); the callback gets {candidates, totalCount}, a candidate
	// {tenantId, tenantName, channel}, or null with the error text.
	function fetchPartyCandidatePage(tenantId, request, callback) {
		callback(null, qsTr("Could not load the organizations"))
	}
	// A page of the counterparties of the organization: the other organizations of its contracts with the number of the
	// contracts in force, being agreed and ended, searched by name, counted and cut by the server. The request has text,
	// activeOnly, offset and count (0 for the count only); the callback gets {counterparties, totalCount}, a counterparty
	// {id, name, kind, isActive, isInAddressBook, activeContractCount, pendingContractCount, endedContractCount, since,
	// lastChangedAt}, or null with the error text.
	function fetchCounterpartyPage(tenantId, request, callback) {
		callback(null, qsTr("Could not load the counterparties"))
	}

	// The draft has the fields of ContractDraftInput: name, description, terms, typeId, effectiveFrom, termDays,
	// validUntil, autoRenew, renewalPeriodDays, renewalNoticeDays, terminationNoticeDays, personalAcceptanceRequired,
	// transitionPeriodDays, parties, links, allocations, references. A party of kind "Group" is a group of the organization
	function createContract(tenantId, draft) {}
	function updateContract(tenantId, contractId, revision, draft) {}
	function addPartyByCode(tenantId, contractId, revision, connectionCode, roleId) {}

	// The commands taking the read revision and a comment: RemoveContract, SubmitContract, CancelContract,
	// RequestContractChanges, ApproveContract, DeclineContract, RevokeContractNotice, GiveContractNonRenewalNotice,
	// RemindContractMembers
	function runCommand(command, tenantId, contractId, revision, comment) {}
	function signContract(tenantId, contractId, revision, position) {}
	function giveNotice(tenantId, contractId, reason, isImmediate) {}
	// The organization gives its own permissions to a party it is linked with, and takes them back.
	// A template role gives the template of the role: the permissions then follow it, permissionIds is not used
	function givePermissions(tenantId, contractId, granteeTenantId, permissionIds, validUntil, comment, templateRoleId) {}
	function withdrawPermissions(tenantId, contractId, allocationId) {}

	// The parties of the contracts the organization may give permissions to now, a page of them, the receivers of the template marked:
	// allocationTargets has contractId, number, name, state, granteeTenantId, granteeName, granteeRoleId, granteeRoleName, isGiven.
	// The parties in the role of the template only. The filter has text and onlyNotGiven; a count of 0 reads all of them
	function fetchAllocationTargets(tenantId, templateRoleId, filter, offset, count) {}
	// The template of a role to many parties at once; the targets are [{contractId, granteeTenantId}].
	// Answered by permissionsGivenToMany with a result for each target: contractId, granteeTenantId, status (Done, Unchanged, Failed), errorMessage
	function givePermissionsToMany(tenantId, templateRoleId, targets) {}
	// The template of a role to every party that matches the filter and has not it yet; answered as givePermissionsToMany
	function givePermissionsToAllMatching(tenantId, templateRoleId, filter) {}

	// The data is the Base64 of the file
	function addAttachment(tenantId, contractId, fileName, mimeType, data, replacesAttachmentId, isInternal) {}
	function fetchAttachment(tenantId, contractId, attachmentId, callback) { callback(null, qsTr("Could not load attachment")) }
	// The ids the organization may give under its contracts, the same the server checks: callback(payload {permissionIds}, errorText)
	function fetchGrantablePermissions(tenantId, callback) { callback(null, qsTr("Could not load the permissions")) }

	// Supply only the fields to change: internalNumber, responsibleUserId, notes, reminderDays.
	function setPrivateInfo(tenantId, contractId, info) {}
	function setAllocationGroups(tenantId, contractId, allocationId, groupIds) {}
	// The groups getting what the parties give the organization: for an allocation, for a contract (no allocationId)
	// or for all contracts (no contractId). inherit drops the choice, so the level above decides; answered as SetContractAllocationGroups
	function setReceivedGroups(tenantId, contractId, allocationId, inherit, groupIds) {}

	// --- The users of the groups of an internal contract ---
	function fetchContractMembers(tenantId, contractId, offset, count, callback) { callback(null, qsTr("Could not load contract members")) }
	function fetchMemberContracts(tenantId) {}
	// The user answers for itself; a refusal gives its reason. Answered by commandSucceeded("AnswerContract", ...)
	function answerContract(tenantId, contractId, revision, isAccepted, comment) {}

	// --- The users of the list of a contract with people ---
	// A page of the list, by name, selected and counted by the server. The request has text, state (empty for every
	// answer, else "Pending", "Accepted" or "Declined"), offset and count; the callback gets {users, totalCount,
	// audienceCount, acceptedCount, declinedCount}, a user {userId, userName, source, addedAt, acceptanceRequired (absent:
	// as the contract), state, answeredAt, comment}, or null with the error text. The counts are of the whole list.
	function fetchContractAudience(tenantId, contractId, request, callback) {
		callback(null, qsTr("Could not load the users of the contract"))
	}
	// A page of the users the organization may add: its members and the users it created, not in the list yet. The
	// request has text, offset and count; the callback gets {candidates, totalCount}, a candidate {userId, userName,
	// isMember}, or null with the error text.
	function fetchContractAudienceCandidates(tenantId, contractId, request, callback) {
		callback(null, qsTr("Could not load the users"))
	}
	// The change has userIds, or allCreatedUsers to add every user the organization created, and acceptanceRequired:
	// -1 as the contract requires it, 0 or 1 for the users added. The callback of these three gets {addedCount,
	// alreadyCount, removedCount, notFound} or null with the error text.
	function addContractAudience(tenantId, contractId, change, callback) {
		callback(null, qsTr("Could not add the users"))
	}
	// The users named by their logins or e-mail addresses, separated by lines, commas or semicolons
	function importContractAudience(tenantId, contractId, text, acceptanceRequired, callback) {
		callback(null, qsTr("Could not add the users"))
	}
	function removeContractAudience(tenantId, contractId, userIds, callback) {
		callback(null, qsTr("Could not remove the users"))
	}

	// --- The contracts of the signed in user, from every organization ---
	// A page of them, the ones in force the user did not answer first. The request has text, state (empty for every
	// answer, else "Pending", "Accepted" or "Declined"), offset and count (0: the counts only); the callback gets
	// {contracts, totalCount, unansweredCount}, a contract {id, number, name, typeName, organizationId, organizationName,
	// state, isTerminating, isExpiring, effectiveStart, periodEnd, endedAt, updatedAt, revision, isInAudience,
	// isAnswerAsked, memberState, answeredAt}, or null with the error text.
	function fetchMyContracts(request, callback) {
		callback(null, qsTr("Could not load your contracts"))
	}
	// The terms of a contract of the user, as its users read them, and its row of fetchMyContracts;
	// the callback gets {contract, myContract} or null with the error text.
	function fetchMyContract(contractId, callback) {
		callback(null, qsTr("Could not load the contract"))
	}
	// A refusal gives its reason in the comment; the callback gets {revision} or null with the error text.
	function answerMyContract(contractId, revision, isAccepted, comment, callback) {
		callback(null, qsTr("Could not send the answer"))
	}

	// --- Catalogs ---
	function fetchPartyRoles(tenantId, includeArchived) {}
	// The role has the fields of PartyRoleInput, an empty roleId for a new one; the template gives the roles grantedRoleIds
	// The requestId of the commands on the catalogs is optional, see catalogRequestFinished
	function savePartyRole(tenantId, role, requestId) {}
	// The roles of the organization in the product the template of a role of the parties may give, into grantableRoles
	function fetchGrantableRoles(tenantId) {}
	function setPartyRoleArchived(tenantId, roleId, isArchived, requestId) {}

	function fetchContractTypes(tenantId, includeArchived) {}
	// The type has the fields of ContractTypeInput, an empty typeId for a new one
	function saveContractType(tenantId, contractType, requestId) {}
	function setContractTypeArchived(tenantId, typeId, isArchived, requestId) {}

	// --- Directory ---
	function fetchDirectoryProfile(tenantId) {}
	// The profile has the fields of DirectoryProfileInput
	function setDirectoryProfile(tenantId, profile) {}
}
