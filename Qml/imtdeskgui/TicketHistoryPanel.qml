// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0
import imtguigql 1.0
import imtdeskImtDeskSdl 1.0
import imtdeskTicketCollectionDocumentServiceSdl 1.0

/*!
	\qmltype TicketHistoryPanel
	\inqmlmodule imtdeskgui
	\brief Execution history of a ticket and entry of work results.

	Shows the actions recorded by the server (status changes, assignments,
	schedule changes, results) and lets an assignee add a result, optionally
	moving the ticket to another workflow status.
*/
Column {
	id: root

	property string ticketId: ""
	property bool canAddResult: false
	property string currentWorkflowStatus: ""
	//! The history is folded by default, so a long one does not push the comments out of sight
	property bool expanded: false

	//! Emitted after a result was stored; the ticket itself may have changed status.
	signal resultAdded(string workflowStatus, string ticketStatus, string stateReason)

	spacing: Style.spacingM

	function refresh(){
		if (root.ticketId === ""){
			refreshTimer.stop()
			historyModel.clear()
			return
		}

		refreshTimer.restart()
	}

	// One change of a ticket is told by several events that come together: the history is read once for them
	Timer {
		id: refreshTimer
		interval: 100
		onTriggered: {
			historyInput.m_ticketId = root.ticketId
			historyRequest.send(historyInput)
		}
	}

	function formatTimestamp(isoStr){
		if (!isoStr){
			return ""
		}
		var d = new Date(isoStr)
		if (isNaN(d.getTime())){
			return isoStr
		}
		return d.toLocaleDateString(Qt.locale(), "d MMM yyyy") + " " + d.toLocaleTimeString(Qt.locale(), "HH:mm")
	}

	function actionTitle(actionTypeId, actionName){
		switch (actionTypeId){
		case "Create": return qsTr("Created")
		case "StatusChanged": return qsTr("Status changed")
		case "Assigned": return qsTr("Assignees changed")
		case "ScheduleChanged": return qsTr("Schedule changed")
		case "PriorityChanged": return qsTr("Priority changed")
		case "Result": return qsTr("Result") + (actionName ? " (" + enumNames.workflowStatusName(actionName) + ")" : "")
		}
		return actionName || actionTypeId
	}

	// Status and priority changes are recorded as "Old -> New" with the enum identifiers
	function descriptionText(actionTypeId, description){
		switch (actionTypeId){
		case "StatusChanged": return enumNames.transitionText(description, enumNames.workflowStatuses)
		case "PriorityChanged": return enumNames.transitionText(description, enumNames.priorities)
		case "Assigned": return description || qsTr("No assignees")
		}
		return description
	}

	onTicketIdChanged: {
		__resultTicketId = ""
		refresh()
	}

	readonly property string keepStatusId: "KeepStatus"
	readonly property TicketEnumNames enumNames: TicketEnumNames {}

	ListModel {
		id: historyModel
	}

	TreeItemModel {
		id: resultStatusModel
		Component.onCompleted: {
			var items = [
						[root.keepStatusId, qsTr("Keep status")],
						["InProgress", enumNames.workflowStatusName("InProgress")],
						["OnHold", enumNames.workflowStatusName("OnHold")],
						["Resolved", enumNames.workflowStatusName("Resolved")],
						["Closed", enumNames.workflowStatusName("Closed")]
					]
			for (var i = 0; i < items.length; i++){
				var index = insertNewItem()
				setData("id", items[i][0], index)
				setData("name", items[i][1], index)
			}
		}
	}

	property TicketHistoryInput historyInput: TicketHistoryInput {}
	property Component resultInputComp: Component { AddTicketResultInput {} }
	property var __resultInput: null
	property bool __resultPending: false
	property string __resultTicketId: ""

	property GqlSdlRequestSender historyRequest: GqlSdlRequestSender {
		gqlCommandId: ImtdeskTicketCollectionDocumentServiceSdlCommandIds.s_ticketHistory

		sdlObjectComp: Component {
			TicketHistoryPayload {
				onFinished: {
					historyModel.clear()
					if (!m_items){
						return
					}
					for (var i = 0; i < m_items.getItemsCount(); i++){
						historyModel.append({
									"actionTypeId": String(m_items.getData("m_actionTypeId", i) || ""),
									"actionName": String(m_items.getData("m_actionName", i) || ""),
									"description": String(m_items.getData("m_description", i) || ""),
									"userName": String(m_items.getData("m_userName", i) || ""),
									"timestamp": String(m_items.getData("m_timestamp", i) || "")
								})
					}
				}
			}
		}
	}

	property GqlSdlRequestSender resultRequest: GqlSdlRequestSender {
		gqlCommandId: ImtdeskTicketCollectionDocumentServiceSdlCommandIds.s_addTicketResult
		requestType: 1

		sdlObjectComp: Component {
			AddTicketResultPayload {
				onFinished: {
					if (root.__resultTicketId !== root.ticketId || root.ticketId === "")
						return
					if (m_success){
						resultInputField.text = ""
						resultStatusCB.currentIndex = 0
						root.resultAdded(String(m_workflowStatus || ""), String(m_status || ""), String(m_stateReason || ""))
						root.refresh()
					}
					else{
						PopupManager.addErrorMessage(qsTr("Unable to save the result. Please try again."), true)
					}
				}
			}
		}

		// The answer of the server names the reason; a server that was not reached gives none
		function onError(message, type){
			PopupManager.addErrorMessage(type !== "" ? message : qsTr("Unable to save the result. Please try again."), true)
			finished(-1)
		}

		onFinished: {
			root.__resultPending = false
			root.__resultTicketId = ""
		}
	}

	CollapsibleSectionHeader {
		title: qsTr("Execution history")
		hint: historyModel.count > 0 ? "(" + historyModel.count + ")" : ""
		expanded: root.expanded
		onToggled: {
			root.expanded = !root.expanded
			if (root.expanded){
				root.refresh()
			}
		}
	}

	Text {
		visible: root.expanded && historyModel.count === 0
		text: qsTr("No recorded actions yet")
		font.pixelSize: Style.fontSizeS
		color: Style.inactiveTextColor
	}

	Repeater {
		model: root.expanded ? historyModel : null

		delegate: Column {
			width: root.width
			spacing: 2

			Row {
				spacing: Style.spacingS

				Text {
					textFormat: Text.PlainText
					text: root.actionTitle(model.actionTypeId, model.actionName)
					font.pixelSize: Style.fontSizeS
					font.bold: true
					color: Style.textColor
				}

				Text {
					textFormat: Text.PlainText
					text: model.userName + "  " + root.formatTimestamp(model.timestamp)
					font.pixelSize: Style.fontSizeS
					color: Style.inactiveTextColor
				}
			}

			Text {
				visible: text !== ""
				width: parent.width
				text: root.descriptionText(model.actionTypeId, model.description)
				wrapMode: Text.Wrap
				textFormat: Text.PlainText
				font.pixelSize: Style.fontSizeS
				color: Style.textColor
			}
		}
	}

	Column {
		visible: root.canAddResult
		width: parent.width
		spacing: Style.spacingS

		Text {
			text: qsTr("Add result")
			font.pixelSize: Style.fontSizeM
			font.bold: true
			color: Style.subtitleColor
		}

		CustomTextField {
			id: resultInputField
			objectName: "TicketResultInput"
			width: parent.width
			height: Style.controlHeightM
			enabled: !root.__resultPending
			placeHolderText: qsTr("Describe what was done...")
		}

		Row {
			spacing: Style.spacingS

			ComboBox {
				id: resultStatusCB
				objectName: "TicketResultStatusCombo"
				width: 180
				height: Style.buttonHeightM
				currentIndex: 0
				enabled: !root.__resultPending
				model: resultStatusModel
			}

			Button {
				objectName: "TicketAddResultButton"
				text: qsTr("Save result")
				enabled: !root.__resultPending && resultInputField.text.trim() !== "" && root.ticketId !== ""
				onClicked: {
					if (root.__resultPending)
						return
					if (root.__resultInput){
						root.__resultInput.destroy()
					}
					root.__resultInput = root.resultInputComp.createObject(root)
					root.__resultInput.m_ticketId = root.ticketId
					root.__resultInput.m_content = resultInputField.text.trim()
					var statusId = resultStatusModel.getData("id", resultStatusCB.currentIndex)
					if (statusId && statusId !== root.keepStatusId){
						root.__resultInput.m_workflowStatus = statusId
					}
					root.__resultTicketId = root.ticketId
					root.__resultPending = true
					root.resultRequest.send(root.__resultInput)
				}
			}
		}
	}
}
