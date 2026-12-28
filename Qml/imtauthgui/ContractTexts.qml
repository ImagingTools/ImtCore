// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
pragma Singleton
import QtQuick 2.12

/**
 * The texts of the contracts shown to the user: the states, the events, the choices,
 * and the dates of the API (ISO, UTC) in the form the user types them (dd.MM.yyyy).
 */
QtObject {
	id: texts

	function contractStateText(state) {
		if (state === "Draft")
			return qsTr("Draft")
		if (state === "Negotiation")
			return qsTr("Negotiation")
		if (state === "Signing")
			return qsTr("Signing")
		if (state === "Rejected")
			return qsTr("Rejected")
		if (state === "Cancelled")
			return qsTr("Cancelled")
		if (state === "Signed")
			return qsTr("Signed")
		if (state === "Active")
			return qsTr("Active")
		if (state === "Expired")
			return qsTr("Expired")
		if (state === "Terminated")
			return qsTr("Terminated")
		if (state === "Superseded")
			return qsTr("Superseded")
		return state || ""
	}

	function partyStateText(state) {
		if (state === "Invited")
			return qsTr("Invited")
		if (state === "Reviewing")
			return qsTr("Reviewing")
		if (state === "ChangesRequested")
			return qsTr("Changes requested")
		if (state === "Approved")
			return qsTr("Approved")
		if (state === "Signed")
			return qsTr("Signed")
		if (state === "Declined")
			return qsTr("Declined")
		if (state === "NoticeGiven")
			return qsTr("Notice given")
		if (state === "Withdrawn")
			return qsTr("Withdrawn")
		return state || ""
	}

	// The answer of a user of a group of an internal contract
	function memberStateText(state) {
		if (state === "Pending" || state === "Transition")
			return qsTr("Not answered")
		if (state === "Accepted")
			return qsTr("Accepted")
		if (state === "Declined")
			return qsTr("Refused")
		return state || ""
	}

	function channelText(channel) {
		if (channel === "Initiator")
			return qsTr("Initiator")
		if (channel === "AddressBook")
			return qsTr("Address book")
		if (channel === "ConnectionCode")
			return qsTr("Connection code")
		if (channel === "Directory")
			return qsTr("Directory")
		if (channel === "CoParty")
			return qsTr("Party of a common contract")
		return channel || ""
	}

	readonly property var referenceTypes: ["Supersedes", "Framework", "Related"]

	function referenceTypeText(referenceType) {
		if (referenceType === "Supersedes")
			return qsTr("Replaces")
		if (referenceType === "Framework")
			return qsTr("Under the framework contract")
		return qsTr("Related to")
	}

	function eventText(eventType) {
		if (eventType === "Created")
			return qsTr("Created")
		if (eventType === "Updated")
			return qsTr("Terms changed")
		if (eventType === "PartyAdded")
			return qsTr("Party added")
		if (eventType === "Submitted")
			return qsTr("Sent to the parties")
		if (eventType === "Cancelled")
			return qsTr("Offer withdrawn")
		if (eventType === "ChangesRequested")
			return qsTr("Changes requested")
		if (eventType === "Approved")
			return qsTr("Approved")
		if (eventType === "Signed")
			return qsTr("Signed")
		if (eventType === "Declined")
			return qsTr("Declined")
		if (eventType === "Concluded")
			return qsTr("Concluded")
		if (eventType === "AttachmentAdded")
			return qsTr("Document attached")
		if (eventType === "AttachmentReplaced")
			return qsTr("Document replaced")
		if (eventType === "NoticeGiven")
			return qsTr("Notice given")
		if (eventType === "NoticeRevoked")
			return qsTr("Notice revoked")
		if (eventType === "Withdrawn")
			return qsTr("Party left")
		if (eventType === "NonRenewalNotice")
			return qsTr("Renewal stopped")
		if (eventType === "PermissionsGiven")
			return qsTr("Permissions given")
		if (eventType === "PermissionsWithdrawn")
			return qsTr("Permissions taken back")
		if (eventType === "Superseded")
			return qsTr("Replaced by a new contract")
		if (eventType === "PrivateInfoChanged")
			return qsTr("Internal data changed")
		if (eventType === "AllocationGroupsChanged")
			return qsTr("Permissions given to groups")
		if (eventType === "ReminderSent")
			return qsTr("Reminder sent")
		if (eventType === "TermsAccepted")
			return qsTr("Terms accepted by a user")
		if (eventType === "TermsDeclined")
			return qsTr("Terms refused by a user")
		if (eventType === "DocumentDistributionChanged")
			return qsTr("Received documents given to groups")
		if (eventType === "DocumentsShared")
			return qsTr("Documents shared")
		if (eventType === "DocumentSharesChanged")
			return qsTr("Access to documents changed")
		if (eventType === "DocumentSharesRevoked")
			return qsTr("Documents taken back")
		if (eventType === "DocumentSharesDeclined")
			return qsTr("Documents refused")
		if (eventType === "DocumentSharesAccepted")
			return qsTr("Documents taken again")
		if (eventType === "PermissionsChanged")
			return qsTr("Permissions changed by the template")
		if (eventType === "AudienceAdded")
			return qsTr("Users added to the list")
		if (eventType === "AudienceRemoved")
			return qsTr("Users removed from the list")
		if (eventType === "FrameworkEndChanged")
			return qsTr("End of the framework contract changed")
		return eventType || ""
	}

	// The framework contract ends for the party before its own notice does, if it gave one
	function endsWithFramework(party) {
		if (!party || !party.frameworkEndAt)
			return false
		return !party.withdrawAt || new Date(party.frameworkEndAt) < new Date(party.withdrawAt)
	}

	// The kinds of the records the journal of a contract can be narrowed to
	function journalFilterItems() {
		return [{"id": "All", "name": qsTr("All entries")},
				{"id": "Terms", "name": qsTr("Terms and signing")},
				{"id": "Permissions", "name": qsTr("Permissions")},
				{"id": "Documents", "name": qsTr("Shared documents")},
				{"id": "Users", "name": qsTr("Answers of the users")},
				{"id": "Internal", "name": qsTr("Internal entries")}]
	}

	// The event types of a kind of journalFilterItems(); empty for all
	function journalFilterTypes(filterId) {
		if (filterId === "Terms")
			return ["Created", "Updated", "PartyAdded", "Submitted", "Cancelled", "ChangesRequested", "Approved", "Signed", "Declined",
					"Concluded", "AttachmentAdded", "AttachmentReplaced", "NoticeGiven", "NoticeRevoked", "Withdrawn", "NonRenewalNotice",
					"Superseded", "FrameworkEndChanged"]
		if (filterId === "Permissions")
			return ["PermissionsGiven", "PermissionsWithdrawn", "AllocationGroupsChanged", "PermissionsChanged"]
		if (filterId === "Documents")
			return ["DocumentDistributionChanged", "DocumentsShared", "DocumentSharesChanged", "DocumentSharesRevoked",
					"DocumentSharesDeclined", "DocumentSharesAccepted"]
		if (filterId === "Users")
			return ["TermsAccepted", "TermsDeclined", "AudienceAdded", "AudienceRemoved"]
		if (filterId === "Internal")
			return ["PrivateInfoChanged", "ReminderSent"]
		return []
	}

	// --- The list of the users of a contract with people ---

	// How a user came into the list
	function audienceSourceText(source) {
		if (source === "Manual")
			return qsTr("Chosen")
		if (source === "Import")
			return qsTr("Imported")
		if (source === "CreatedUsers")
			return qsTr("Created users")
		if (source === "Filter")
			return qsTr("By a filter")
		if (source === "UserRequest")
			return qsTr("Asked by the user")
		return source || ""
	}

	// Whether the user must accept the terms: the entry's own choice, or the contract's when it has none
	function audienceAcceptanceText(acceptanceRequired, contractRequires) {
		if (acceptanceRequired === true)
			return qsTr("Must accept")
		if (acceptanceRequired === false)
			return qsTr("Signed automatically")
		return contractRequires === true ? qsTr("Must accept (as the contract)") : qsTr("Signed automatically (as the contract)")
	}

	// The choices of the acceptance for the users added: -1 as the contract, 1 required, 0 not required
	function audienceAcceptanceItems() {
		return [{"id": "-1", "name": qsTr("As the contract requires")},
				{"id": "1", "name": qsTr("The users must accept")},
				{"id": "0", "name": qsTr("Signed automatically")}]
	}

	// The answers the list is filtered by; empty for every answer
	// The answer of the user to a contract of its own (GetMyContracts)
	function myContractAnswerText(contract) {
		if (!contract)
			return ""
		if (contract.memberState === "Accepted")
			return qsTr("Accepted")
		if (contract.memberState === "Declined")
			return qsTr("Refused")
		var isInForce = contract.state === "Signed" || contract.state === "Active"
		if (!isInForce)
			return qsTr("Not answered")
		return contract.isAnswerAsked === true ? qsTr("Waiting for your answer") : qsTr("In force, you may refuse it")
	}

	function audienceStateItems() {
		return [{"id": "All", "name": qsTr("Every answer")},
				{"id": "Pending", "name": qsTr("Not answered")},
				{"id": "Accepted", "name": qsTr("Accepted")},
				{"id": "Declined", "name": qsTr("Refused")}]
	}

	// What a change of the list did
	function audienceChangeText(change) {
		var parts = []
		if (change.addedCount > 0)
			parts.push(qsTr("Users added to the list: %1").arg(change.addedCount))
		if (change.alreadyCount > 0)
			parts.push(qsTr("already in the list: %1").arg(change.alreadyCount))
		if (change.removedCount > 0)
			parts.push(qsTr("Users removed from the list: %1").arg(change.removedCount))
		var notFound = change.notFound || []
		if (notFound.length > 0)
			parts.push(qsTr("not found: %1").arg(notFound.length > 10 ? notFound.slice(0, 10).join(", ") + " …" : notFound.join(", ")))
		return parts.length > 0 ? parts.join("; ") : qsTr("Nothing changed")
	}

	// An import that did not find every name: the names themselves stay in the field of the dialog
	function importRemainderText(change) {
		var parts = []
		if (change.addedCount > 0)
			parts.push(qsTr("Users added to the list: %1").arg(change.addedCount))
		if (change.alreadyCount > 0)
			parts.push(qsTr("already in the list: %1").arg(change.alreadyCount))
		parts.push(qsTr("not found: %1").arg(change.notFound.length))
		return parts.join("; ") + ". " + qsTr("The names not found are left in the field: correct or remove them.")
	}

	// --- The permissions an organization gives ---

	// The groups of the permissions of the product (TenantManagementApiClient.allPermissions) the organization holds,
	// as PermissionsTableView.rebuildFromFlatArray takes them
	function scopedPermissionGroups(groups, scopeIds) {
		var allowed = {}
		for (var i = 0; i < scopeIds.length; i++)
			allowed[String(scopeIds[i])] = true
		var result = []
		for (var g = 0; g < groups.length; g++) {
			var entries = groups[g].entries || []
			var allowedEntries = []
			for (var e = 0; e < entries.length; e++) {
				if (allowed[String(entries[e].permissionId)])
					allowedEntries.push(entries[e])
			}
			if (allowedEntries.length > 0)
				result.push({"groupId": groups[g].groupId, "groupName": groups[g].groupName, "entries": allowedEntries})
		}
		return result
	}

	// The names of the permissions, joined; an id unknown to the product stays an id
	function permissionNames(ids, groups) {
		var names = []
		for (var i = 0; i < ids.length; i++) {
			var name = ""
			for (var g = 0; g < groups.length && name === ""; g++) {
				var entries = groups[g].entries || []
				for (var e = 0; e < entries.length; e++) {
					if (entries[e].permissionId === ids[i]) {
						name = entries[e].displayName || ""
						break
					}
				}
			}
			names.push(name !== "" ? name : ids[i])
		}
		return names.join(", ")
	}

	// The names of the groups, joined; their count while a name is not known. The items are the ones of a data provider: {id, title}
	function groupsText(ids, items) {
		var list = ids || []
		if (list.length === 0)
			return qsTr("Nobody")
		var names = []
		for (var i = 0; i < list.length; i++) {
			var name = ""
			for (var k = 0; k < items.length && name === ""; k++) {
				if (String(items[k].id) === String(list[i]))
					name = items[k].title || ""
			}
			if (name === "")
				return list.length === 1 ? qsTr("1 group") : qsTr("%1 groups").arg(list.length)
			names.push(name)
		}
		return names.join(", ")
	}

	// The roles with a template of the organization, its own ones and the system ones: [{roleId, name, templatePermissionIds}]
	function templateRoles(roles, tenantId) {
		var result = []
		for (var i = 0; i < roles.length; i++) {
			var role = roles[i]
			if (role.isArchived || (!role.isSystem && role.ownerTenantId !== tenantId))
				continue
			if (!role.templatePermissionIds || role.templatePermissionIds.length === 0)
				continue
			result.push(role)
		}
		return result
	}

	function __pad(value) {
		return value < 10 ? "0" + value : String(value)
	}

	// How a user got connected to an organization (UserConnectionChannel)
	function connectionChannelText(channel) {
		if (channel === "Code")
			return qsTr("By the connection code")
		if (channel === "Directory")
			return qsTr("Through the directory")
		if (channel === "Invitation")
			return qsTr("By an invitation")
		if (channel === "Contract")
			return qsTr("By a contract")
		if (channel === "Creation")
			return qsTr("Created by the organization")
		return ""
	}

	// The state of a contract a user proposed (ContractProposalStatus)
	function proposalStatusText(status) {
		if (status === "Pending")
			return qsTr("Waiting for the organization")
		if (status === "Accepted")
			return qsTr("Accepted, being prepared")
		if (status === "Declined")
			return qsTr("Declined")
		if (status === "Withdrawn")
			return qsTr("Withdrawn")
		return ""
	}

	// "dd.MM.yyyy" of a time of the API, empty for none
	function dateText(isoTime) {
		if (!isoTime || isoTime === "")
			return ""
		var date = new Date(isoTime)
		if (isNaN(date.getTime()))
			return ""
		return texts.__pad(date.getDate()) + "." + texts.__pad(date.getMonth() + 1) + "." + date.getFullYear()
	}

	function dateTimeText(isoTime) {
		if (!isoTime || isoTime === "")
			return ""
		var date = new Date(isoTime)
		if (isNaN(date.getTime()))
			return ""
		return texts.dateText(isoTime) + " " + texts.__pad(date.getHours()) + ":" + texts.__pad(date.getMinutes())
	}

	// The time of the API of a typed "dd.MM.yyyy": the start of the day, local time; empty for none or a wrong date
	function isoOfDate(text) {
		var parts = text ? text.trim().split(".") : []
		if (parts.length !== 3)
			return ""
		var date = new Date(Number(parts[2]), Number(parts[1]) - 1, Number(parts[0]))
		if (isNaN(date.getTime()) || date.getDate() !== Number(parts[0]))
			return ""
		return date.toISOString()
	}

	function isDateTextValid(text) {
		return !text || text.trim() === "" || texts.isoOfDate(text) !== ""
	}

	// --- The date fields (DateTimePickerElementView) ---

	function setPickerIso(picker, isoTime) {
		picker.setDateAsString(texts.dateText(isoTime))
	}

	// The time of the API of the date of the field, empty for none
	function pickerIso(picker) {
		return texts.isoOfDate(picker.getDateAsString())
	}

	// The time of the API of the end of the date of the field: a last day is in force until midnight. Empty for none
	function pickerEndIso(picker) {
		var start = texts.pickerIso(picker)
		if (start === "")
			return ""
		var date = new Date(start)
		date.setHours(23, 59, 59, 0)
		return date.toISOString()
	}

	// --- The choices of the enumerations: [{id, name}] ---

	function referenceTypeItems() {
		var result = []
		for (var i = 0; i < texts.referenceTypes.length; i++)
			result.push({"id": texts.referenceTypes[i], "name": texts.referenceTypeText(texts.referenceTypes[i])})
		return result
	}

	readonly property var linkSchemes: ["Mesh", "Star", "Manual"]

	function linkSchemeText(scheme) {
		if (scheme === "Star")
			return qsTr("One party linked with every other one")
		if (scheme === "Manual")
			return qsTr("Chosen by the initiator")
		return qsTr("Every party linked with every other one")
	}

	function linkSchemeItems() {
		var result = []
		for (var i = 0; i < texts.linkSchemes.length; i++)
			result.push({"id": texts.linkSchemes[i], "name": texts.linkSchemeText(texts.linkSchemes[i])})
		return result
	}

	function yesNoText(value) {
		return value ? qsTr("Yes") : qsTr("No")
	}

	function periodText(startIso, endIso) {
		var start = texts.dateText(startIso)
		var end = texts.dateText(endIso)
		if (start === "" && end === "")
			return ""
		return (start !== "" ? start : qsTr("not started")) + " – " + (end !== "" ? end : qsTr("open-ended"))
	}
}
