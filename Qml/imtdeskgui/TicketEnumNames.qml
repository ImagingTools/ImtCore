// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12

/*!
	\qmltype TicketEnumNames
	\inqmlmodule imtdeskgui
	\brief Display names of the enum values of tickets and tasks (type, status, workflow status, priority, ...).

	The server sends the enum values as identifiers (e.g. "InProgress"); every view of the desk
	shows them through this object, so each name is translated in one place.
*/
QtObject {
	id: root

	readonly property var ticketTypes: [
		["AccessRequest", qsTr("Access request")],
		["SupportRequest", qsTr("Support request")],
		["FeatureRequest", qsTr("Feature request")],
		["BugReport", qsTr("Bug report")]
	]

	readonly property var statuses: [
		["Open", qsTr("Open")],
		["Closed", qsTr("Closed")]
	]

	readonly property var workflowStatuses: [
		["New", qsTr("New")],
		["Triaged", qsTr("Triaged")],
		["Assigned", qsTr("Assigned")],
		["InProgress", qsTr("In progress")],
		["OnHold", qsTr("On hold")],
		["Resolved", qsTr("Resolved")],
		["Closed", qsTr("Closed")],
		["Rejected", qsTr("Rejected")]
	]

	readonly property var priorities: [
		["Low", qsTr("Low")],
		["Medium", qsTr("Medium")],
		["High", qsTr("High")],
		["Critical", qsTr("Critical")]
	]

	readonly property var stateReasons: [
		["None", qsTr("None")],
		["Completed", qsTr("Completed")],
		["NotPlanned", qsTr("Not planned")],
		["Reopened", qsTr("Reopened")]
	]

	readonly property var sourceKinds: [
		["Internal", qsTr("Internal")],
		["External", qsTr("External")]
	]

	// Statuses of the tasks (the work on a ticket)
	readonly property var taskStatuses: [
		["Planned", qsTr("Planned")],
		["InProgress", qsTr("In progress")],
		["OnHold", qsTr("On hold")],
		["Done", qsTr("Done")],
		["Cancelled", qsTr("Cancelled")]
	]

	function nameOf(list, id){
		var key = String(id === undefined || id === null ? "" : id)
		for (var i = 0; i < list.length; i++){
			if (list[i][0] === key){
				return list[i][1]
			}
		}

		return key
	}

	function ticketTypeName(id){ return nameOf(root.ticketTypes, id) }
	function statusName(id){ return nameOf(root.statuses, id) }
	function workflowStatusName(id){ return nameOf(root.workflowStatuses, id) }
	function priorityName(id){ return nameOf(root.priorities, id) }
	function stateReasonName(id){ return nameOf(root.stateReasons, id) }
	function sourceKindName(id){ return nameOf(root.sourceKinds, id) }
	function taskStatusName(id){ return nameOf(root.taskStatuses, id) }

	//! Fills a TreeItemModel with the {id, name} pairs of a list
	function fillModel(model, list){
		model.clear()
		for (var i = 0; i < list.length; i++){
			var index = model.insertNewItem()
			model.setData("id", list[i][0], index)
			model.setData("name", list[i][1], index)
		}
	}

	//! "InProgress -> Resolved" as the server records a change, with the names translated
	function transitionText(text, list){
		var parts = String(text || "").split(" -> ")
		if (parts.length !== 2){
			return String(text || "")
		}

		return nameOf(list, parts[0]) + " → " + nameOf(list, parts[1])
	}
}
