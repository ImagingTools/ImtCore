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

	//! Emitted after a result was stored; the ticket itself may have changed status.
	signal resultAdded(string workflowStatus)

	spacing: Style.spacingM

	function refresh(){
		if (root.ticketId === ""){
			historyModel.clear()
			return
		}

		historyInput.m_ticketId = root.ticketId
		historyRequest.send(historyInput)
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
		case "Result": return qsTr("Result") + (actionName ? " (" + actionName + ")" : "")
		}
		return actionName || actionTypeId
	}

	onTicketIdChanged: refresh()

	ListModel {
		id: historyModel
	}

	TreeItemModel {
		id: resultStatusModel
		Component.onCompleted: {
			var items = [
						["", qsTr("Keep status")],
						["InProgress", qsTr("In progress")],
						["OnHold", qsTr("On hold")],
						["Resolved", qsTr("Resolved")],
						["Closed", qsTr("Closed")]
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

		sdlObjectComp: Component {
			AddTicketResultPayload {
				onFinished: {
					if (m_success){
						resultInputField.text = ""
						resultStatusCB.currentIndex = 0
						root.resultAdded(m_workflowStatus ? String(m_workflowStatus) : "")
						root.refresh()
					}
				}
			}
		}

		onFinished: {
			if (status < 0){
				PopupManager.addErrorMessage(qsTr("Unable to save the result"), true)
			}
		}
	}

	Text {
		text: qsTr("Execution history")
		font.pixelSize: Style.fontSizeM
		font.bold: true
		color: Style.subtitleColor
	}

	Text {
		visible: historyModel.count === 0
		text: qsTr("No recorded actions yet")
		font.pixelSize: Style.fontSizeS
		color: Style.inactiveTextColor
	}

	Repeater {
		model: historyModel

		delegate: Column {
			width: root.width
			spacing: 2

			Row {
				spacing: Style.spacingS

				Text {
					text: root.actionTitle(model.actionTypeId, model.actionName)
					font.pixelSize: Style.fontSizeS
					font.bold: true
					color: Style.textColor
				}

				Text {
					text: model.userName + "  " + root.formatTimestamp(model.timestamp)
					font.pixelSize: Style.fontSizeS
					color: Style.inactiveTextColor
				}
			}

			Text {
				visible: model.description !== ""
				width: parent.width
				text: model.description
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
				model: resultStatusModel
			}

			Button {
				objectName: "TicketAddResultButton"
				text: qsTr("Save result")
				enabled: resultInputField.text.trim() !== "" && root.ticketId !== ""
				onClicked: {
					if (root.__resultInput){
						root.__resultInput.destroy()
					}
					root.__resultInput = root.resultInputComp.createObject(root)
					root.__resultInput.m_ticketId = root.ticketId
					root.__resultInput.m_content = resultInputField.text.trim()
					var statusId = resultStatusModel.getData("id", resultStatusCB.currentIndex)
					if (statusId && statusId !== ""){
						root.__resultInput.m_workflowStatus = statusId
					}
					root.resultRequest.send(root.__resultInput)
				}
			}
		}
	}
}
