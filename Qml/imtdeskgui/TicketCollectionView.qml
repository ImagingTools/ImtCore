// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import imtgui 1.0
import imtcolgui 1.0
import imtcontrols 1.0
import imtguigql 1.0
import imtdocgui 1.0
import imtauthgui 1.0
import imtdeskImtDeskSdl 1.0
import imtdeskTicketCollectionDocumentServiceSdl 1.0
import imtbaseCollectionDocumentServiceSdl 1.0
import imtbaseUndoManagerSdl 1.0
import imtbaseComplexCollectionFilterSdl 1.0
import com.imtcore.imtqml 1.0

RemoteCollectionView {
	id: container

	property string permissionPath: ""
	collectionId: "Tickets"
	gqlGetListCommandId: ImtdeskImtDeskSdlCommandIds.s_ticketsList
	documentCollectionFilter: null

	// The assignees are users of the authorization server of the desk. A product whose tickets are kept
	// by a central desk (its Support page) works with another one and turns them off.
	property bool showAssignees: true

	// Start and due dates belong to the work on a ticket (tasks), not to the customer request itself.
	// They are shown only where tickets still stand in for tasks (the desk itself).
	property bool showSchedule: false

	// List commands of the projects and the installed products a ticket may be about; empty hides them
	property string projectsCommandId: ""
	property string projectsTitleField: "name"
	property string installedProductsCommandId: ""
	// An installed product is referred to by its catalog ID <ProductId>-<ClientId>
	property string installedProductsIdField: "productId"
	property string installedProductsTitleField: "productId"
	// Field of an installed product holding its project: the project of a ticket then follows its installed product
	property string installedProductsProjectField: ""

	// Project ID -> project name, for the project column
	property var projectTitles: ({})

	Component.onCompleted: {
		table.setSortingInfo(TicketItemDataTypeMetaInfo.s_createdAt, "DESC")
		table.nonSortableColumns = [TicketItemDataTypeMetaInfo.s_assignee, TicketItemDataTypeMetaInfo.s_projectId]
		registerFieldFilterDelegate("statusFilter", statusDelegateFilterComp)
		registerFieldFilterDelegate("priorityFilter", priorityDelegateFilterComp)
		if (container.showAssignees){
			registerFieldFilterDelegate("assignedToMeFilter", assignedToMeDelegateFilterComp)
			registerFieldFilterDelegate("withoutAssigneesFilter", withoutAssigneesDelegateFilterComp)
		}
		registerFieldFilterDelegate("reportedByMeFilter", reportedByMeDelegateFilterComp)
		if (container.projectsCommandId !== ""){
			registerFieldFilterDelegate("projectFilter", projectFilterComp)
			projectTitlesProvider.updateModel()
		}
		if (container.installedProductsCommandId !== ""){
			registerFieldFilterDelegate("installedProductFilter", installedProductFilterComp)
		}
	}

	// Columns the server lists but this view does not show
	function getHiddenColumnIds(){
		let hiddenIds = []
		if (!container.showAssignees){
			hiddenIds.push(String(TicketItemDataTypeMetaInfo.s_assignee))
		}
		if (!container.showSchedule){
			hiddenIds.push(String(TicketItemDataTypeMetaInfo.s_startDate))
			hiddenIds.push(String(TicketItemDataTypeMetaInfo.s_dueDate))
		}
		if (container.projectsCommandId === ""){
			hiddenIds.push(String(TicketItemDataTypeMetaInfo.s_projectId))
		}
		if (container.installedProductsCommandId === ""){
			hiddenIds.push(String(TicketItemDataTypeMetaInfo.s_installedProductId))
		}

		return hiddenIds
	}

	function removeHiddenColumns(){
		if (!table.headers){
			return
		}

		let hiddenIds = container.getHiddenColumnIds()
		for (let i = table.headers.getItemsCount() - 1; i >= 0; i--){
			if (hiddenIds.indexOf(String(table.getHeaderId(i))) >= 0){
				table.headers.removeElement(i)
			}
		}
	}

	onHeadersChanged: {
		container.removeHiddenColumns()
		table.setColumnContentById(TicketItemDataTypeMetaInfo.s_projectId, projectCellDelegateComp)
		table.setColumnContentById(TicketItemDataTypeMetaInfo.s_createdAt, createdAtCellDelegateComp)
		table.setColumnContentById(TicketItemDataTypeMetaInfo.s_status, statusCellDelegateComp)
		table.setColumnContentById(TicketItemDataTypeMetaInfo.s_priority, priorityCellDelegateComp)
		table.setColumnContentById(TicketItemDataTypeMetaInfo.s_ticketType, ticketTypeCellDelegateComp)
		table.setColumnContentById(TicketItemDataTypeMetaInfo.s_workflowStatus, workflowStatusCellDelegateComp)
		table.setColumnContentById(TicketItemDataTypeMetaInfo.s_sourceKind, sourceKindCellDelegateComp)

		table.setColumnTextFunction(TicketItemDataTypeMetaInfo.s_projectId, container.getProjectTitle)
		table.setColumnTextFunction(TicketItemDataTypeMetaInfo.s_createdAt, Functions.dateTimeText)
		table.setColumnTextFunction(TicketItemDataTypeMetaInfo.s_status, enumNames.statusName)
		table.setColumnTextFunction(TicketItemDataTypeMetaInfo.s_priority, enumNames.priorityName)
		table.setColumnTextFunction(TicketItemDataTypeMetaInfo.s_ticketType, enumNames.ticketTypeName)
		table.setColumnTextFunction(TicketItemDataTypeMetaInfo.s_workflowStatus, enumNames.workflowStatusName)
		table.setColumnTextFunction(TicketItemDataTypeMetaInfo.s_sourceKind, enumNames.sourceKindName)

		if (table.headers.getItemsCount() > 0){
			container.applyColumnWidths()
		}
	}

	function getProjectTitle(value){
		let projectId = String(value || "")

		return container.projectTitles[projectId] || projectId
	}

	// The number is short and the title is what people read: fixed widths for the rest, title takes what is left.
	function applyColumnWidths(){
		ticketTableDecoratorModel.clear()
		let cellWidthModel = ticketTableDecoratorModel.addTreeModel("CellWidth")
		for (let i = 0; i < table.headers.getItemsCount(); i++){
			let headerId = String(table.getHeaderId(i))
			let width = -1
			if (headerId === String(TicketItemDataTypeMetaInfo.s_number)){
				width = Style.buttonWidthXL
			}
			else if (headerId === String(TicketItemDataTypeMetaInfo.s_status) || headerId === String(TicketItemDataTypeMetaInfo.s_priority)){
				width = Style.sizeHintXXXS
			}
			else if (headerId === String(TicketItemDataTypeMetaInfo.s_assignee) || headerId === String(TicketItemDataTypeMetaInfo.s_createdAt)){
				width = Style.sizeHintXXS
			}
			let index = cellWidthModel.insertNewItem()
			cellWidthModel.setData("Width", width, index)
		}
		table.tableDecorator = ticketTableDecoratorModel
	}

	TreeItemModel {
		id: ticketTableDecoratorModel
	}

	CollectionDataProvider {
		id: projectTitlesProvider
		commandId: container.projectsCommandId
		fields: ["id", container.projectsTitleField]

		onModelUpdated: {
			let titles = {}
			for (let i = 0; i < collectionModel.getItemsCount(); i++){
				titles[String(collectionModel.getData("id", i))] = String(collectionModel.getData(container.projectsTitleField, i))
			}
			container.projectTitles = titles
		}
	}

	readonly property TicketEnumNames enumNames: TicketEnumNames {}

	// Enum values come as identifiers; these cells show their translated names
	Component {
		id: ticketTypeCellDelegateComp
		TableCellDelegateBase {
			id: ticketTypeDelegate
			onReused: ticketTypeLabel.text = enumNames.ticketTypeName(ticketTypeDelegate.getValue())

			Text {
				id: ticketTypeLabel
				anchors.verticalCenter: parent.verticalCenter
				anchors.left: parent.left
				anchors.leftMargin: Style.marginM
				anchors.right: parent.right
				anchors.rightMargin: Style.marginM
				elide: Text.ElideRight
				font.pixelSize: Style.fontSizeM
				color: Style.textColor
			}
		}
	}

	Component {
		id: workflowStatusCellDelegateComp
		TableCellDelegateBase {
			id: workflowStatusDelegate
			onReused: workflowStatusLabel.text = enumNames.workflowStatusName(workflowStatusDelegate.getValue())

			Text {
				id: workflowStatusLabel
				anchors.verticalCenter: parent.verticalCenter
				anchors.left: parent.left
				anchors.leftMargin: Style.marginM
				anchors.right: parent.right
				anchors.rightMargin: Style.marginM
				elide: Text.ElideRight
				font.pixelSize: Style.fontSizeM
				color: Style.textColor
			}
		}
	}

	Component {
		id: sourceKindCellDelegateComp
		TableCellDelegateBase {
			id: sourceKindDelegate
			onReused: sourceKindLabel.text = enumNames.sourceKindName(sourceKindDelegate.getValue())

			Text {
				id: sourceKindLabel
				anchors.verticalCenter: parent.verticalCenter
				anchors.left: parent.left
				anchors.leftMargin: Style.marginM
				anchors.right: parent.right
				anchors.rightMargin: Style.marginM
				elide: Text.ElideRight
				font.pixelSize: Style.fontSizeM
				color: Style.textColor
			}
		}
	}

	Component {
		id: projectCellDelegateComp
		TableCellDelegateBase {
			id: projectDelegate

			function updateText(){
				projectLabel.text = container.getProjectTitle(projectDelegate.getValue())
			}

			onReused: projectDelegate.updateText()

			Connections {
				target: container

				function onProjectTitlesChanged(){
					projectDelegate.updateText()
				}
			}

			Text {
				id: projectLabel
				anchors.verticalCenter: parent.verticalCenter
				anchors.left: parent.left
				anchors.leftMargin: Style.marginM
				anchors.right: parent.right
				anchors.rightMargin: Style.marginM
				elide: Text.ElideRight
				font.pixelSize: Style.fontSizeM
				color: Style.textColor
			}
		}
	}

	Component {
		id: projectFilterComp
		CollectionFieldFilterDelegate {
			name: qsTr("Project")
			commandId: container.projectsCommandId
			fields: ["id", container.projectsTitleField]
			titleField: container.projectsTitleField
			textFilterFieldIds: [container.projectsTitleField]
			sortByField: container.projectsTitleField
			defaultFieldFilter.m_fieldId: "ProjectId"
		}
	}

	Component {
		id: installedProductFilterComp
		CollectionFieldFilterDelegate {
			name: qsTr("Installed product")
			commandId: container.installedProductsCommandId
			fields: [container.installedProductsIdField, container.installedProductsTitleField]
			idField: container.installedProductsIdField
			titleField: container.installedProductsTitleField
			textFilterFieldIds: [container.installedProductsTitleField]
			sortByField: container.installedProductsTitleField
			defaultFieldFilter.m_fieldId: "InstalledProductId"
		}
	}


	Component {
		id: createdAtCellDelegateComp
		TableCellDateDelegate {}
	}

	Component {
		id: priorityCellDelegateComp
		TableCellDelegateBase {
			id: priorityDelegate

			readonly property var _priorityColors: ({
				"Low": Style.greenColor,
				"Medium": Style.middleAccentColor,
				"High": Style.errorTextColor,
				"Critical": Style.negativeAccentColor
			})

			onReused: {
				var val = priorityDelegate.getValue()
				priorityLabel.text = val ? enumNames.priorityName(String(val)) : ""
				priorityCircle.color = _priorityColors[val] || Style.buttonInactiveTextColor
			}

			Row {
				anchors.verticalCenter: parent.verticalCenter
				anchors.left: parent.left
				anchors.leftMargin: Style.marginM
				spacing: Style.spacingS

				Rectangle {
					id: priorityCircle
					anchors.verticalCenter: parent.verticalCenter
					width: 10
					height: 10
					radius: width / 2
					color: Style.buttonInactiveTextColor
				}

				Text {
					id: priorityLabel
					anchors.verticalCenter: parent.verticalCenter
					font.pixelSize: Style.fontSizeM
					color: Style.textColor
				}
			}
		}
	}

	Component {
		id: statusCellDelegateComp
		TableCellDelegateBase {
			id: statusDelegate

			onReused: {
				var val = String(statusDelegate.getValue())
				statusBadge.value = val === String("Open") ? 0 : 1
			}

			TicketBadge {
				id: statusBadge
				anchors.verticalCenter: parent.verticalCenter
				anchors.left: parent.left
				anchors.leftMargin: Style.marginM
				height: 25
				badgeType: "status"
			}
		}
	}

	Component {
		id: statusDelegateFilterComp
		FieldFilterDelegate {
			name: qsTr("Status")
			defaultFieldFilter.m_fieldId: "Status"
			defaultFieldFilter.m_filterValueType: "Integer"

			function createOptions(){
				createAndAddOption("0", qsTr("Open"), "", true)
				createAndAddOption("1", qsTr("Closed"), "", true)
			}
		}
	}

	Component {
		id: priorityDelegateFilterComp
		FieldFilterDelegate {
			name: qsTr("Priority")
			defaultFieldFilter.m_fieldId: "Priority"
			defaultFieldFilter.m_filterValueType: "Integer"

			function createOptions(){
				createAndAddOption("0", qsTr("Low"), "", true)
				createAndAddOption("1", qsTr("Medium"), "", true)
				createAndAddOption("2", qsTr("High"), "", true)
				createAndAddOption("3", qsTr("Critical"), "", true)
			}
		}
	}

	Component {
		id: assignedToMeDelegateFilterComp
		EnableableFilterDelegate {
			name: qsTr("Assigned to me")
			defaultFieldFilter.m_fieldId: "AssigneeIds"
			defaultFieldFilter.m_filterValueType: "String"
			defaultFieldFilter.m_filterOperations: ["Contains"]
			filterValue: AuthorizationController.getUserId()
		}
	}

	Component {
		id: withoutAssigneesDelegateFilterComp
		EnableableFilterDelegate {
			name: qsTr("Without assignees")
			defaultFieldFilter.m_fieldId: "AssigneeIds"
			defaultFieldFilter.m_filterValueType: "String"
			defaultFieldFilter.m_filterOperations: ["Equal"]
			filterValue: ""
			allowEmptyFilterValue: true
		}
	}

	Component {
		id: reportedByMeDelegateFilterComp
		EnableableFilterDelegate {
			name: qsTr("Reported by me")
			defaultFieldFilter.m_fieldId: "ReporterId"
			defaultFieldFilter.m_filterValueType: "String"
			defaultFieldFilter.m_filterOperations: ["Equal"]
			filterValue: AuthorizationController.getUserId()
		}
	}

	commandsDelegateComp: Component {
		DocCollectionViewDelegate {
			collectionView: container

			Component.onCompleted: {
				registerDocumentType("Ticket", qsTr("Ticket"))
				addDocumentView("Ticket", "TicketEditor", ticketEditorComp, ticketDataControllerFactory)
			}

			Component {
				id: ticketEditorComp

				TicketEditor {
					id: ticketEditor
					showAssignees: container.showAssignees
					showSchedule: container.showSchedule
					projectsCommandId: container.projectsCommandId
					projectsTitleField: container.projectsTitleField
					installedProductsCommandId: container.installedProductsCommandId
					installedProductsIdField: container.installedProductsIdField
					installedProductsTitleField: container.installedProductsTitleField
					installedProductsProjectField: container.installedProductsProjectField
					commandsControllerComp: Component {
						id: ticketGqlCommandsComp
						GqlBasedCommandsController {
							typeId: "Ticket"
						}
					}
					commandsPanelVisible: isNewIssue

					onDocumentSaved: {
						if (isNewIssue){
							if (ticketEditor.representationController){
								ticketEditor.representationController.updateRepresentationFromDocument()
							}
						}
					}
				}
			}

			Component {
				id: ticketDataControllerFactory

				DocumentRepresentationController {
					id: root

					// The context types a new ticket can link to only come with the server representation.
					requestRepresentationOnCreate: true
					waitForUpdatesBeforeSave: true

					representationModel: TicketData {
						m_status: "Open"
						m_ticketType: "SupportRequest"
						m_priority: "Medium"
						m_stateReason: "None"
						m_accessLevel: "FullAccess"
					}

					// The server refuses a ticket that was shown before, e.g. the user is no longer assigned to it
					property bool accessLost: false
					property bool __isShown: false

					// The state the server knows, to see what an update changes
					property string __knownStatus: ""
					// The server completes the sent change: a new comment gets its ID, a status sets the fields that depend on it
					property bool __isCompletedByServer: false

					function __hasNewComments(){
						let comments = representationModel.hasComments() ? representationModel.m_comments : null
						for (let i = comments ? comments.count - 1 : -1; i >= 0; --i){
							if (!comments.get(i).item.m_id){
								return true
							}
						}
						return false
					}

					function updateRepresentationFromDocument(){
						startUpdateRepresentation(documentId, representationModel)

						documentIdInput.m_id = documentId
						documentIdInput.m_collectionId = container.collectionId

						getTicketRequest.send(documentIdInput)
					}

					function updateDocumentFromRepresentation(){
						startUpdateDocument(documentId)

						if (root.__hasNewComments() || String(representationModel.m_workflowStatus) !== root.__knownStatus){
							root.__isCompletedByServer = true
						}

						updateTicketInput.m_documentId = documentId
						updateTicketInput.m_ticket = representationModel

						return updateTicketRequest.send(updateTicketInput)
					}

					property DocumentId documentIdInput: DocumentId {}
					property GqlSdlRequestSender getTicketRequest: GqlSdlRequestSender {
						permissionPath: container.permissionPath
						gqlCommandId: ImtdeskTicketCollectionDocumentServiceSdlCommandIds.s_getTicketRepresentation
						sdlObjectComp: Component {
							TicketData {
								onFinished: {
									root.__isShown = true
									root.accessLost = false
									root.representationModel.copyFrom(this)
									root.__knownStatus = String(m_workflowStatus)
									root.representationUpdated(root.documentId, root.representationModel)
								}
							}
						}

						function onError(message, type){
							// Only an answer of the server has a type, a lost connection says nothing about the access
							if (root.__isShown && type !== ""){
								// The editor tells the user
								root.accessLost = true
								root.updateRepresentationFailed(root.documentId, "")
								return
							}

							root.updateRepresentationFailed(root.documentId, message)
						}
					}

					property UpdateTicketInput updateTicketInput: UpdateTicketInput {}
					property GqlSdlRequestSender updateTicketRequest: GqlSdlRequestSender {
						permissionPath: container.permissionPath
						gqlCommandId: ImtdeskTicketCollectionDocumentServiceSdlCommandIds.s_updateTicketFromRepresentation
						requestType: 1
						sdlObjectComp: Component {
							DocumentOperationStatus {
								onFinished: {
									if (m_status === "Success"){
										root.documentUpdated(root.documentId)
										// Any other change is in the representation already
										if (root.__isCompletedByServer && updateTicketRequest.isLatestResponse()){
											root.__isCompletedByServer = false
											root.updateRepresentationFromDocument()
										}
									}
									else{
										root.updateDocumentFailed(root.documentId, m_message)
										// The server refused the change and keeps the ticket as it was
										root.updateRepresentationFromDocument()
									}
								}
							}
						}

						function onError(message, type){
							root.updateDocumentFailed(root.documentId, message)
							// The server refused the change and keeps the ticket as it was
							if (type !== ""){
								root.updateRepresentationFromDocument()
							}
						}
					}
				}
			}
		}
	}
}
