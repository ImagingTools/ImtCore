// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
// TEMPORARY: removed QtQuick.Controls import (was used for Popup, now using PopupView)
import Acf 1.0
import imtgui 1.0
import imtcolgui 1.0
import imtcontrols 1.0
import imtguigql 1.0
import imtdocgui 1.0
import imtauthgui 1.0
import imtauthTenantsSdl 1.0
import imtauthTenantCollectionDocumentServiceSdl 1.0
import imtbaseCollectionDocumentServiceSdl 1.0
import imtbaseUndoManagerSdl 1.0
import imtbaseComplexCollectionFilterSdl 1.0
import imtauthTenantMembershipsSdl 1.0

RemoteCollectionView {
	id: container

	property string permissionPath: ""
	collectionId: "Tenants"
	gqlGetListCommandId: ImtauthTenantsSdlCommandIds.s_getTenantList
	documentCollectionFilter: null
	additionalFieldIds: [
		TenantItemDataTypeMetaInfo.s_id,
		TenantItemDataTypeMetaInfo.s_name,
		TenantItemDataTypeMetaInfo.s_tenantRelationScope
	]

	Component.onCompleted: {
		table.setSortingInfo(TenantItemDataTypeMetaInfo.s_createdAt, "DESC")
		table.nonSortableColumns = [TenantItemDataTypeMetaInfo.s_parentTenantName, TenantItemDataTypeMetaInfo.s_ownerId,TenantItemDataTypeMetaInfo.s_isActive, TenantItemDataTypeMetaInfo.s_membersCount, TenantItemDataTypeMetaInfo.s_tenantRelationScope]
		registerFieldFilterDelegate("isActiveFilter", isActiveDelegateFilterComp)
		registerFieldFilterDelegate("tenantRelationFilter", tenantRelationDelegateFilterComp)
	}

	onCommandActivated: {
		if (commandId === "Switch") {
			let indexes = table.getSelectedIndexes()
			if (indexes.length === 1) {
				let tenantId = table.elements.getData("id", indexes[0])
				if (!container.tenantIsActive(indexes[0])) {
					let tenantName = table.elements.getData("name", indexes[0])
					ModalDialogManager.openDialog(activateDialogComp, {"tenantId": tenantId, "tenantName": tenantName || tenantId, "openEditor": false})
					return
				}
				container.switchToTenant(tenantId)
			}
		} else if (commandId === "Leave") {
			let indexes = table.getSelectedIndexes()
			if (indexes.length === 1) {
				let tenantId = table.elements.getData("id", indexes[0])
				let tenantName = table.elements.getData("name", indexes[0])
				ModalDialogManager.openDialog(leaveConfirmDialogComp, {"tenantId": tenantId, "tenantName": tenantName || tenantId})
			}
		}
	}

	Component {
		id: leaveConfirmDialogComp
		MessageDialog {
			property string tenantId: ""
			property string tenantName: ""
			width: Style.sizeHintM
			title: qsTr("Leave organization")
			message: qsTr("Are you sure you want to leave \"%1\"?").arg(tenantName)
			onFinished: {
				if (buttonId == Enums.yes) {
					container.leaveTenant(tenantId)
				}
			}
		}
	}

	// --- Notifications that change the organizations of the user (handled by tenantManagementApiClient) ---
	property GqlBasedTenantManagementApiClient tenantManagementApiClient: GqlBasedTenantManagementApiClient {
		roleNavigationPath: container.collectionId + "/Role/"
	}
	property GqlBasedContractsApiClient contractsApiClient: GqlBasedContractsApiClient {}
	property string __notificationContractId: ""
	property string __notificationTenantId: ""
	property string __roleToOpenId: ""
	property string __contractsToOpenTenantId: ""

	NavigableItem {
		parentSegment: container.collectionId
		paths: ["Contracts", "Contract", "Role"]
		forwardRest: false

		// "Role/<id>" and "Contract/<id>" in the current organization, "Contract/<organization>/<id>" in any of the user's
		onActivated: {
			var tenantId = AuthorizationController.getTenantId()
			if (matchedPath === "Contracts") {
				if (tenantId !== "") {
					container.__contractsToOpenTenantId = tenantId
					NavigationController.navigate(container.collectionId + "/Tenant/" + tenantId, {})
				}
				return
			}
			var objectId = restPath.length > 0 ? restPath[restPath.length - 1] : ""
			if (restPath.length === 2 && restPath[0] !== tenantId) {
				// The guarded switch also applies to routes replayed from navigation history.
				container.switchToTenantAndNavigate(restPath[0], [matchedPath].concat(restPath), params, "")
				return
			}
			if (restPath.length < 1 || restPath.length > 2 || tenantId === "")
				return
			container.__notificationTenantId = tenantId
			if (matchedPath === "Role")
				container.__roleToOpenId = objectId
			else
				container.__notificationContractId = objectId
			// Through the path of the document: it waits for the document types of a view just built
			NavigationController.navigate(container.collectionId + "/Tenant/" + tenantId, {})
		}
	}

	Connections {
		target: container.tenantManagementApiClient
		function onSubscriptionInvitationAccepted(tenantId, membershipId) {
			container.doUpdateGui()
		}
		function onSubscriptionOwnershipTransferred(tenantId) {
			container.doUpdateGui()
		}
		function onSubscriptionsResumed() {
			container.doUpdateGui()
		}
	}

	onHeadersChanged: {
		table.setColumnContentById(TenantItemDataTypeMetaInfo.s_membersCount, membersCountCellDelegateComp)
		table.setColumnContentById(TenantItemDataTypeMetaInfo.s_ownerId, ownerIdCellDelegateComp)
		table.setColumnContentById(TenantItemDataTypeMetaInfo.s_createdAt, createdAtCellDelegateComp)
		table.setColumnContentById(TenantItemDataTypeMetaInfo.s_updatedAt, updatedAtCellDelegateComp)
		table.setColumnContentById(TenantItemDataTypeMetaInfo.s_isActive, isActiveCellDelegateComp)
		table.setColumnContentById(TenantItemDataTypeMetaInfo.s_tenantRelationScope, tenantRelationScopeCellDelegateComp)
		table.setColumnContentById(TenantItemDataTypeMetaInfo.s_parentTenantName, parentTenantNameCellDelegateComp)
	}

	Component {
		id: tenantRelationScopeCellDelegateComp
		TableCellDelegateBase {
			id: tenantRelationScopeDelegate

			property string scopeValue: ""

			onReused: {
				if (rowIndex >= 0 && tenantRelationScopeDelegate && tenantRelationScopeDelegate.rowDelegate && tenantRelationScopeDelegate.rowDelegate.tableItem){
					let scope = tenantRelationScopeDelegate.rowDelegate.tableItem.elements.getData(TenantItemDataTypeMetaInfo.s_tenantRelationScope, rowIndex);
					scopeValue = scope ? scope : ""
				}
			}

			function scopeText(scope){
				if (scope === "Owner"){
					return qsTr("Owner")
				}
				if (scope === "Creator"){
					return qsTr("Creator")
				}
				if (scope === "Member"){
					return qsTr("Member")
				}
				if (scope === "Delegated"){
					return qsTr("Delegated")
				}

				return scope
			}

			Text {
				anchors.verticalCenter: parent.verticalCenter
				anchors.left: parent.left
				anchors.leftMargin: Style.marginM
				font.pixelSize: Style.fontSizeM
				color: Style.textColor
				text: tenantRelationScopeDelegate.scopeText(tenantRelationScopeDelegate.scopeValue)
			}
		}
	}

	Component {
		id: membersCountCellDelegateComp
		TableCellDelegateBase {
			id: membersCountDelegate

			onReused: {
				var val = membersCountDelegate.getValue()
				membersCountLabel.text = val !== undefined && val !== null ? val.toString() : "0"
			}

			Text {
				id: membersCountLabel
				anchors.verticalCenter: parent.verticalCenter
				anchors.left: parent.left
				anchors.leftMargin: Style.marginM
				font.pixelSize: Style.fontSizeM
				color: Style.textColor
			}
		}
	}

	Component {
		id: parentTenantNameCellDelegateComp
		TableCellDelegateBase {
			id: parentTenantNameDelegate

			// The colors stay bound to the style, so they follow a theme change
			property string parentName: ""

			onReused: {
				var val = parentTenantNameDelegate.getValue()
				parentTenantNameDelegate.parentName = val !== undefined && val !== null ? val.toString() : ""
			}

			Text {
				id: parentTenantNameLabel
				anchors.verticalCenter: parent.verticalCenter
				anchors.left: parent.left
				anchors.right: parent.right
				anchors.leftMargin: Style.marginM
				anchors.rightMargin: Style.marginM
				elide: Text.ElideRight
				font.pixelSize: Style.fontSizeM
				text: parentTenantNameDelegate.parentName !== "" ? parentTenantNameDelegate.parentName : qsTr("No parent")
				color: parentTenantNameDelegate.parentName !== "" ? Style.textColor : Style.inactiveTextColor
			}
		}
	}

	Component {
		id: ownerIdCellDelegateComp
		TableCellDelegateBase {
			id: ownerIdDelegate

			onReused: {
				var val = ownerIdDelegate.getValue()
				ownerIdLabel.text = val !== undefined && val !== null ? val.toString() : ""
			}

			Text {
				id: ownerIdLabel
				anchors.verticalCenter: parent.verticalCenter
				anchors.left: parent.left
				anchors.leftMargin: Style.marginM
				width: parent.width - 2 * Style.marginM
				font.pixelSize: Style.fontSizeM
				color: Style.textColor
				elide: Text.ElideRight
			}
		}
	}

	Component {
		id: createdAtCellDelegateComp
		TableCellDateDelegate {}
	}

	Component {
		id: updatedAtCellDelegateComp
		TableCellDateDelegate {}
	}

	Component {
		id: isActiveCellDelegateComp
		TableCellDelegateBase {
			id: isActiveDelegate

			property bool isActive: false

			onReused: {
				isActiveDelegate.isActive = isActiveDelegate.getValue() ? true : false
			}

			Row {
				anchors.verticalCenter: parent.verticalCenter
				anchors.left: parent.left
				anchors.leftMargin: Style.marginM
				spacing: Style.spacingS

				Rectangle {
					id: isActiveIndicator
					anchors.verticalCenter: parent.verticalCenter
					width: 10
					height: 10
					radius: width / 2
					color: isActiveDelegate.isActive ? Style.successColor : Style.neutralEmphasisColor
				}

				Text {
					id: isActiveLabel
					anchors.verticalCenter: parent.verticalCenter
					font.pixelSize: Style.fontSizeM
					color: Style.textColor
					text: isActiveDelegate.isActive ? qsTr("Active") : qsTr("Inactive")
				}
			}
		}
	}

	Component {
		id: isActiveDelegateFilterComp
		FieldFilterDelegate {
			name: qsTr("Status")
			defaultFieldFilter.m_fieldId: "IsActive"
			defaultFieldFilter.m_filterValueType: "Bool"

			function createOptions(){
				createAndAddOption("true", qsTr("Active"), "", true)
				createAndAddOption("false", qsTr("Inactive"), "", true)
			}
		}
	}

	Component {
		id: tenantRelationDelegateFilterComp
		FieldFilterDelegate {
			name: qsTr("My organizations")

			function createOptions(){
				createAndAddOption("owner", qsTr("I am owner"), "", true)
				createAndAddOption("member", qsTr("I am member"), "", true)
			}

			Component.onCompleted: {
				setFieldFilterForOption("owner", ownerFieldFilterComp.createObject(this))
				setFieldFilterForOption("member", memberFieldFilterComp.createObject(this))
			}

			Component {
				id: ownerFieldFilterComp
				FieldFilter {
					m_fieldId: "TenantRelationScope"
					m_filterValueType: "String"
					m_filterOperations: ["Equal"]
					m_filterValue: "Owner"
				}
			}

			Component {
				id: memberFieldFilterComp
				FieldFilter {
					m_fieldId: "TenantRelationScope"
					m_filterValueType: "String"
					m_filterOperations: ["Equal"]
					m_filterValue: "Member"
				}
			}

		}
	}

	// --- Switch to organization ---
	function canSwitchOrganization() {
		if (AuthorizationController.canSwitchTenantImplicitly(MainDocumentService.dirtyDocumentsExists()))
			return true
		PopupManager.addWarningMessage(qsTr("Save or close your edited documents before switching organizations."), true)
		return false
	}

	function switchToTenant(tenantId) {
		if (tenantId === AuthorizationController.currentTenantId) {
			return
		}

		if (container.canSwitchOrganization())
			AuthorizationController.selectTenant(tenantId || "")
	}

	function openTenantDocument(tenantId) {
		if (!tenantId) return

		if (!commandsDelegate){
			return
		}

		if (!commandsDelegate.documentManager){
			return
		}

		var tenantDocumentService = commandsDelegate.documentManager
		if (!tenantDocumentService){
			console.error("Unable to open tenant document. Error: Document manager is invalid")
			return
		}
		tenantDocumentService.openDocument("Tenant", tenantId)
	}

	function requestOpenTenantDocument(tenantId, tenantName, isActive) {
		if (!tenantId) return
		if (tenantId === AuthorizationController.currentTenantId) {
			openTenantDocument(tenantId)
			return
		}

		if (isActive === false) {
			ModalDialogManager.openDialog(activateDialogComp, {"tenantId": tenantId, "tenantName": tenantName || tenantId, "openEditor": true})
			return
		}

		// An organization is edited from inside it: the switch is asked about, it changes the menu, the data and the permissions
		ModalDialogManager.openDialog(switchDialogComp, {"tenantId": tenantId, "tenantName": tenantName || tenantId})
	}

	function tenantIsActive(index) {
		return table.elements.getData(TenantItemDataTypeMetaInfo.s_isActive, index) !== false
	}

	// The relation of the current user to the organization of a row; empty when there is none, e.g. for the superuser
	function tenantRelationScope(elementsModel, index) {
		let scope = elementsModel.getData(TenantItemDataTypeMetaInfo.s_tenantRelationScope, index)
		return scope ? String(scope) : ""
	}

	function tenantIsEditable(elementsModel, index) {
		return relationRules.isEditable(container.tenantRelationScope(elementsModel, index))
	}

	TenantRelationRules {
		id: relationRules
	}

	// An inactive organization cannot be switched to, so it is activated first.
	function activateTenant(tenantId, openEditor) {
		if (!container.canSwitchOrganization())
			return
		if (openEditor) {
			NavigationController.setPending(container.collectionId, ["Tenant", tenantId], {})
		}

		AuthorizationController.activateTenant(tenantId)
	}

	Component {
		id: switchDialogComp
		MessageDialog {
			property string tenantId: ""
			property string tenantName: ""
			width: Style.sizeHintM
			title: qsTr("Switch organization")
			message: AuthorizationController.currentTenantName !== ""
				? qsTr("An organization is edited from inside it. To open \"%1\" you leave \"%2\" and work in the opened one: the menu, the data and the permissions become its own. Switch to it?").arg(tenantName).arg(AuthorizationController.currentTenantName)
				: qsTr("An organization is edited from inside it. To open \"%1\" you work in it: the menu, the data and the permissions become its own. Switch to it?").arg(tenantName)
			onFinished: {
				if (buttonId == Enums.yes) {
					container.switchToTenantAndNavigate(tenantId, ["Tenant", tenantId], {}, tenantName)
				}
			}
		}
	}

	Component {
		id: activateDialogComp
		MessageDialog {
			property string tenantId: ""
			property string tenantName: ""
			property bool openEditor: false
			width: Style.sizeHintM
			title: qsTr("Activate organization")
			message: qsTr("\"%1\" is inactive. Activate it and switch to it?").arg(tenantName)
			onFinished: {
				if (buttonId == Enums.yes) {
					container.activateTenant(tenantId, openEditor)
				}
			}
		}
	}

	// An organization is edited from inside it.
	// Switching rebuilds this view; the document navigation of the rebuilt one picks up the pending path when it registers.
	function switchToTenantAndNavigate(tenantId, rest, params, tenantName) {
		if (!container.canSwitchOrganization())
			return
		NavigationController.setPending(container.collectionId, rest, params)
		container.__switchingTenantId = tenantId
		container.__switchingTenantName = tenantName || ""
		AuthorizationController.selectTenant(tenantId || "")
	}

	// The switch made by this view is told when it is done: the user sees where they work now
	property string __switchingTenantId: ""
	property string __switchingTenantName: ""

	function closeTenantEditorsForSwitch(activeTenantId) {
		if (!commandsDelegate){
			console.error("Unable to close tenant editor. Error: 'commandsDelegate' is invalid")
			return
		}

		if (!commandsDelegate.documentManager){
			console.error("Unable to close tenant editor. Error: 'documentManager' is invalid")
			return
		}

		var tenantDocumentService = commandsDelegate.documentManager
		if (!tenantDocumentService)
			return

		var openedDocumentIds = tenantDocumentService.getOpenedDocumentIds()
		for (var i = 0; i < openedDocumentIds.length; ++i) {
			var openedId = openedDocumentIds[i]
			var openedObjectId = tenantDocumentService.getDocumentObjectId
				? tenantDocumentService.getDocumentObjectId(openedId)
				: ""

			if (activeTenantId !== "" && openedObjectId === activeTenantId)
				continue

			tenantDocumentService.closeDocument(openedId, true)
		}
	}

	// A removed organization leaves the organization switcher
	Connections {
		target: container.dataController

		function onElementsRemoved(elementIds){
			AuthorizationController.notifyOrganizationsChanged()
		}
	}

	Connections {
		target: AuthorizationController

		function onCheckImplicitTenantSwitch(request){
			if (container.commandsDelegate && MainDocumentService.hasUnsavedDocuments(container.commandsDelegate.documentManager))
				request.blocked = true
		}

		function onTenantSelected(tenantId){
			container.closeTenantEditorsForSwitch(tenantId || "")
			if (container.__switchingTenantId !== "" && container.__switchingTenantId === tenantId && container.__switchingTenantName !== "")
				PopupManager.addInfoMessage(qsTr("You are now working in the organization \"%1\".").arg(container.__switchingTenantName), true)
			container.__switchingTenantId = ""
			container.__switchingTenantName = ""
		}

		function onTenantSelectionFailed(message){
			delete NavigationController.pending[container.collectionId]
			container.__switchingTenantId = ""
			container.__switchingTenantName = ""
		}
	}

	// --- Leave organization ---
	function leaveTenant(tenantId) {
		if (!tenantId) return
		__leaveTenantId = tenantId
		__findMembershipForLeaveInput.m_userId = AuthorizationController.userTokenProvider.userId
		__findMembershipForLeaveInput.m_tenantId = tenantId
		__findMembershipForLeaveSender.send(__findMembershipForLeaveInput)
	}

	property string __leaveTenantId: ""

	property FindMembershipInput __findMembershipForLeaveInput: FindMembershipInput {}
	property GqlSdlRequestSender __findMembershipForLeaveSender: GqlSdlRequestSender {
		permissionPath: container.permissionPath
		gqlCommandId: ImtauthTenantMembershipsSdlCommandIds.s_findMembership

		sdlObjectComp: Component {
			FindMembershipPayload {
				onFinished: {
					if (m_membership && m_membership.m_id && m_membership.m_id !== "") {
						container.__removeMembershipForLeaveInput.m_membershipId = m_membership.m_id
						container.__removeMembershipForLeaveSender.send(container.__removeMembershipForLeaveInput)
					} else if (m_errorMessage && m_errorMessage !== "") {
						PopupManager.addErrorMessage(m_errorMessage, true)
					}
				}
			}
		}

		function onError(message, type) {
			PopupManager.addErrorMessage(message, true)
		}
	}

	property RemoveMembershipInput __removeMembershipForLeaveInput: RemoveMembershipInput {}
	property GqlSdlRequestSender __removeMembershipForLeaveSender: GqlSdlRequestSender {
		permissionPath: container.permissionPath
		requestType: 1
		gqlCommandId: ImtauthTenantMembershipsSdlCommandIds.s_removeMembership

		sdlObjectComp: Component {
			RemoveMembershipPayload {
				onFinished: {
					if (m_success) {
						// If we left the currently selected tenant, deselect it
						if (container.__leaveTenantId === AuthorizationController.currentTenantId) {
							AuthorizationController.selectTenant("")
						} else {
							container.doUpdateGui()
						}
					} else if (m_errorMessage && m_errorMessage !== "") {
						PopupManager.addErrorMessage(m_errorMessage, true)
					}
				}
			}
		}

		function onError(message, type) {
			PopupManager.addErrorMessage(message, true)
		}
	}

	commandsDelegateComp: Component {
		DocCollectionViewDelegate {
			id: tenantCommandsDelegate
			revisionsPermissionPath: "/OrganizationManagement/Revisions"
			collectionView: container

			function createNewTenantDocument(){
				if (!documentManager){
					console.error("Unable to create object. Error: Document manager is invalid")
					return
				}

				documentManager.createDocument("Tenant")
			}

			// Created inside an organization the new one becomes its sub-organization
			function onNew(){
				createNewTenantDocument()
			}

			// The dialog names what is removed; the server refuses an organization with sub-organizations and says why
			function onRemove(params){
				let indexes = collectionView.table.getSelectedIndexes()
				let elementsModel = collectionView.table.elements
				if (indexes.length === 1 && elementsModel && elementsModel.containsKey("name", indexes[0])){
					tenantCommandsDelegate.removeDialogTitle = qsTr("Remove organization")
					tenantCommandsDelegate.removeMessage = qsTr("Remove the organization \"%1\"?").arg(elementsModel.getData("name", indexes[0]))
				}
				else{
					tenantCommandsDelegate.removeDialogTitle = qsTr("Remove organizations")
					tenantCommandsDelegate.removeMessage = qsTr("Remove %1 organizations?").arg(indexes.length)
				}

				ModalDialogManager.openDialog(tenantCommandsDelegate.removeDialogComp, {})
			}

			function onEdit(){
				if (!collectionView){
					console.error("Unable to edit element. Error: Collection view is invalid")
					return
				}

				if (!documentManager){
					console.error("Unable to edit elements. Error: Document manager is invalid")
					return
				}

				let elementsModel = collectionView.table.elements
				if (!elementsModel){
					console.error("Unable to edit document. Error: Elements for collection view is invalid")
					return
				}

				let indexes = collectionView.table.getSelectedIndexes()
				for (let i = 0; i < indexes.length; ++i){
					let index = indexes[i]
					if (!elementsModel.containsKey("id", index)){
						continue
					}


					let tenantId = elementsModel.getData("id", index)
					let tenantName = elementsModel.containsKey("name", index)
							? elementsModel.getData("name", index)
							: tenantId
					if (!container.tenantIsEditable(elementsModel, index)) {
						PopupManager.addInfoMessage(qsTr("Only the members of \"%1\" can edit it.").arg(tenantName), true)
						return
					}

					if (tenantId && tenantId !== AuthorizationController.currentTenantId){
						container.requestOpenTenantDocument(tenantId, tenantName, container.tenantIsActive(index))
						return
					}
				}

				for (let i = 0; i < indexes.length; ++i){
					let index = indexes[i]
					if (!elementsModel.containsKey("id", index)){
						console.error("Unable to edit element. Field: 'id' does not exists in the table model")
						return
					}

					if (!elementsModel.containsKey("typeId", index)){
						console.error("Unable to edit element. Field: 'typeId' does not exists in the table model")
						return
					}

					let tenantId = elementsModel.getData("id", index)
					let typeId = elementsModel.getData("typeId", index)


					documentManager.openDocument(typeId, tenantId)
				}
			}

			function updateStateCustomCommands(selection, commandsController, elementsModel){
				let singleSelection = selection && selection.length === 1
				let switchEnabled = false
				let leaveEnabled = false
				if (singleSelection) {
					let row = selection[0]

					let tenantId = elementsModel.getData("id", row)
					let scope = container.tenantRelationScope(elementsModel, row)

					switchEnabled = relationRules.canSwitch(scope, tenantId === AuthorizationController.currentTenantId)
					leaveEnabled = relationRules.canLeave(scope)
				}
				commandsController.setCommandIsEnabled("Switch", switchEnabled)
				commandsController.setCommandIsEnabled("Leave", leaveEnabled)

				let editEnabled = selection && selection.length > 0
				for (let i = 0; editEnabled && i < selection.length; i++) {
					editEnabled = container.tenantIsEditable(elementsModel, selection[i])
				}
				if (!editEnabled) {
					commandsController.setCommandIsEnabled("Edit", false)
				}
			}

			Component.onCompleted: {
				registerDocumentType("Tenant", qsTr("Organization"))
				addDocumentView("Tenant", "TenantEditor", tenantEditorComp, tenantDataControllerFactory)
			}

			Component {
				id: tenantEditorComp

				TenantEditor {
					id: tenantEditor
					apiClient: container.tenantManagementApiClient
					contractsApiClient: container.contractsApiClient
					propertiesControllerComp: tenantPropertiesControllerFactory
					openContractsPage: tenantEditor.tenantData && container.__contractsToOpenTenantId !== ""
						&& tenantEditor.tenantData.m_id === container.__contractsToOpenTenantId
						&& AuthorizationController.getTenantId() === container.__contractsToOpenTenantId
					onContractsPageOpenHandled: container.__contractsToOpenTenantId = ""
					contractToOpenId: tenantEditor.tenantData && tenantEditor.tenantData.m_id === container.__notificationTenantId
						&& AuthorizationController.getTenantId() === container.__notificationTenantId ? container.__notificationContractId : ""

					onContractOpenHandled: {
						container.__notificationContractId = ""
					}
					roleToOpenId: tenantEditor.tenantData && tenantEditor.tenantData.m_id === container.__notificationTenantId
						&& AuthorizationController.getTenantId() === container.__notificationTenantId ? container.__roleToOpenId : ""

					onRoleOpenHandled: {
						container.__roleToOpenId = ""
					}
					commandsControllerComp: Component {
						GqlBasedCommandsController {
							typeId: "Tenant"
						}
					}
					commandsPanelVisible: isNewTenant

					// The save of a new organization is reported more than once.
					property bool creationHandled: false

					onDocumentSaved: {
						// A new or renamed organization shows in the organization switcher
						AuthorizationController.notifyOrganizationsChanged()

						if (!isNewTenant || tenantEditor.creationHandled){
							return
						}

						tenantEditor.creationHandled = true
						let tenantId = tenantCommandsDelegate.documentManager.getDocumentObjectId(tenantEditor.documentId)
						let isInactive = tenantEditor.tenantData && tenantEditor.tenantData.m_isActive === false
						let tenantName = tenantEditor.tenantData ? tenantEditor.tenantData.m_name : ""

						// A stored organization is edited only from inside it, so the creation document is done
						tenantCommandsDelegate.documentManager.closeDocument(tenantEditor.documentId)
						if (isInactive){
							PopupManager.addInfoMessage(qsTr("The organization \"%1\" was created inactive. Activate it to work in it.").arg(tenantName), true)
							return
						}
						container.switchToTenantAndNavigate(tenantId, ["Tenant", tenantId], {}, tenantName)
					}
				}
			}

			Component {
				id: tenantDataControllerFactory

				TenantRepresentationController {
					collectionId: container.collectionId
					permissionPath: container.permissionPath
				}
			}

			Component {
				id: tenantPropertiesControllerFactory

				TenantPropertiesRepresentationController {
					collectionId: container.collectionId
					permissionPath: container.permissionPath
				}
			}
		}
	}
}
