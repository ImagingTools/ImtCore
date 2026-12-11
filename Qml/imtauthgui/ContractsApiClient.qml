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
	property var contracts: []
	// The groups of the organization getting what the parties give it under all its contracts, read with the contracts
	property var receivedGroupIds: []
	// The contract last read, its private part of the organization and its journal
	property var contract: null
	property var privateInfo: null
	property var events: []
	// The organizations that can be added to a contract: the address book and the co-parties
	property var partyCandidates: []

	signal contractsReceived()
	signal contractReceived(string contractId)
	signal eventsReceived(string contractId)
	signal partyCandidatesReceived()
	// A command on a contract succeeded: its name is the one of the API, e.g. "SubmitContract"
	signal commandSucceeded(string command, string contractId, int revision)
	signal commandFailed(string command, string errorMessage)
	signal attachmentReceived(string attachmentId, string fileName, string mimeType, string data)
	// A contract the organization takes part in changed, whoever changed it
	// A contract changed; the user who changed it, empty when unknown
	signal contractNotified(string contractId, string tenantId, string sourceUserId, string sourceUserName)

	// --- The users of the groups of an internal contract ---
	// The users of the groups bound by the contract last read: [{userId, userName, groupIds, groupNames, state, answeredAt, comment}],
	// state Pending, Accepted or Declined; legacy servers may also return Transition
	property var contractMembers: []
	property int contractMemberCount: 0
	property int contractMembersAcceptedCount: 0
	property int contractMembersUnansweredCount: 0
	// The internal contracts binding the groups of the user, as list items with memberState
	property var memberContracts: []

	signal contractMembersReceived(string contractId)
	signal contractMembersFailed(string contractId)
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
	function fetchContracts(tenantId) {}
	// The callback belongs to one page and one request, rather than a shared last response.
	function fetchContractList(tenantId, membersOnly, callback) {
		callback(null, qsTr("Could not load contracts"))
	}
	function fetchContract(tenantId, contractId) {}
	function fetchEvents(tenantId, contractId) {}
	function fetchPartyCandidates(tenantId) {}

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
	function fetchAttachment(tenantId, contractId, attachmentId) {}

	// Supply only the fields to change: internalNumber, responsibleUserId, notes, reminderDays.
	function setPrivateInfo(tenantId, contractId, info) {}
	function setAllocationGroups(tenantId, contractId, allocationId, groupIds) {}
	// The groups getting what the parties give the organization: for an allocation, for a contract (no allocationId)
	// or for all contracts (no contractId). inherit drops the choice, so the level above decides; answered as SetContractAllocationGroups
	function setReceivedGroups(tenantId, contractId, allocationId, inherit, groupIds) {}

	// --- The users of the groups of an internal contract ---
	function fetchContractMembers(tenantId, contractId, offset, count) {}
	function fetchMemberContracts(tenantId) {}
	// The user answers for itself; a refusal gives its reason. Answered by commandSucceeded("AnswerContract", ...)
	function answerContract(tenantId, contractId, revision, isAccepted, comment) {}

	// --- Catalogs ---
	function fetchPartyRoles(tenantId, includeArchived) {}
	// The role has the fields of PartyRoleInput, an empty roleId for a new one; the template gives the roles grantedRoleIds
	function savePartyRole(tenantId, role) {}
	// The roles of the organization in the product the template of a role of the parties may give, into grantableRoles
	function fetchGrantableRoles(tenantId) {}
	function setPartyRoleArchived(tenantId, roleId, isArchived) {}

	function fetchContractTypes(tenantId, includeArchived) {}
	// The type has the fields of ContractTypeInput, an empty typeId for a new one
	function saveContractType(tenantId, contractType) {}
	function setContractTypeArchived(tenantId, typeId, isArchived) {}

	// --- Directory ---
	function fetchDirectoryProfile(tenantId) {}
	// The profile has the fields of DirectoryProfileInput
	function setDirectoryProfile(tenantId, profile) {}
}
