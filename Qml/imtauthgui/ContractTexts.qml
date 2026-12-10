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
		if (state === "Pending")
			return qsTr("Not answered")
		if (state === "Accepted")
			return qsTr("Accepted")
		if (state === "Declined")
			return qsTr("Declined")
		if (state === "Transition")
			return qsTr("Not answered, keeps the replaced contract")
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
			return qsTr("Terms declined by a user")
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
		return eventType || ""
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
