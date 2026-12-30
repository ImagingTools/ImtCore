// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcolgui 1.0
import imtcontrols 1.0
import imtgui 1.0
import imtguigql 1.0
import imtdocgui 1.0
import imtauthgui 1.0

/**
 * TenantMembersPage
 *
 * Members tab — list / create / edit / exclude tenant members.
 * Extends SimpleCollectionPage with custom header buttons, the standard table
 * of members and invitations, and member-specific commands (invite, exclude, role management).
 * The server searches the invitations and the members and gives them a portion at a time
 * (OrganizationMemberDataProvider); every command reads the loaded rows again.
 */
SimpleCollectionPage {
	id: membersPage

	entityName: qsTr("User")
	entityNamePlural: qsTr("Members")
	descriptionText: qsTr("Manage the members of the organization. Users created here become members; an external user stays outside of it, and the organization remains the creator of both.")

	documentManager: apiClient ? apiClient.userDocumentManager : null
	objectTypeId: apiClient ? apiClient.userObjectTypeId : ""

	dataProvider: OrganizationMemberDataProvider {
		id: membersProvider
		apiClient: membersPage.apiClient
		tenantId: membersPage.model ? (membersPage.model.m_id || "") : ""
	}
	managePermissionIds: ["/OrganizationManagement/Members/Edit/Add", "/OrganizationManagement/Members/Edit/Change", "/OrganizationManagement/Members/Edit/Invite", "/OrganizationManagement/Members/Edit/Exclude", "/OrganizationManagement/Members/Edit/ChangeRole"]
	createPermissionIds: ["/OrganizationManagement/Members/Edit/Add"]
	editPermissionIds: ["/OrganizationManagement/Members/Edit/Change", "/OrganizationManagement/Members/Edit/ChangeRole"]
	deletePermissionIds: ["/OrganizationManagement/Members/Edit/Exclude"]

	readonly property bool __canCreateMember: stateManager
		? stateManager.hasAnyPermission(createPermissionIds)
		: false
	readonly property bool __canInviteMember: stateManager
		? stateManager.canInviteOrganizationMember
		: false
	readonly property bool __canEditMember: stateManager
		? stateManager.hasAnyPermission(editPermissionIds)
		: false
	readonly property bool __canExcludeMember: stateManager
		? stateManager.canExcludeOrganizationMember
		: false

	columnIds: ["name", "role", "status", "details", "actions"]
	columnNames: [qsTr("Name"), qsTr("Role"), qsTr("Status"), qsTr("Details"), ""]
	columnWidthPercents: [25, 17, 13, 39, 6]
	columnDelegateIds: ["actions"]
	columnDelegateComponents: [memberActionsCellComp]

	headerButtonsComponent: memberHeaderButtonsComp

	// Creates a member of the organization, or an external user that stays outside of it
	function createUser(isExternal) {
		if (!membersPage.__canCreateMember || !membersPage.apiClient)
			return
		membersPage.apiClient.nextUserIsExternal = isExternal
		membersPage.createTitle = isExternal ? qsTr("Create External User") : ""
		membersPage.openCreate()
	}

	function __isExternalUser(itemId) {
		var item = membersPage.__findItemById(itemId)
		return item ? item.kind === "external" : false
	}

	function removeItem(id) {
		if (membersPage.apiClient) {
			var tenantId = membersPage.model ? membersPage.model.m_id : ""
			if (id.indexOf("inv_") === 0)
				membersPage.apiClient.revokeInvitation(id.substring(4))
			else
				membersPage.apiClient.removeMember(tenantId, id)
		}
	}

	function confirmTransferOwnership() {
		var isCreator = membersPage.model && membersPage.model.m_creatorId === membersPage.model.m_currentUserId
		var note = isCreator
			? qsTr("Only the new owner can give the ownership back. As the creator you can still manage the organization, but its documents open to you only with a role.")
			: qsTr("Only the new owner can give the ownership back. You stay a member with the roles and permissions given to you.")
		ModalDialogManager.showConfirmationDialog(
			qsTr("Transfer Ownership"),
			qsTr("Are you sure you want to transfer ownership to \"%1\"?").arg(memberActionMenu.targetUserName) + "\n\n" + note,
			function(result) {
				if (result === Enums.yes && membersPage.apiClient) {
					var tid = membersPage.model ? membersPage.model.m_id : ""
					membersPage.apiClient.transferOwnership(tid, memberActionMenu.targetUserId)
				}
			}, true
		)
	}

	// Tells what an exclusion means before it is confirmed
	readonly property string __excludeNote: qsTr("Access to the documents of the organization ends at once and comes back only with a new invitation. The documents stay in the organization.")
	readonly property int __maxNamesInQuestion: 5

	// Declared on the page: a callback declared inside the popup component loses the page on the web
	function confirmExcludeMember(userId, userName) {
		membersPage.__confirmExclusion([userId], qsTr("Exclude Member"),
			qsTr("Are you sure you want to exclude \"%1\" from this organization?").arg(userName) + "\n\n" + membersPage.__excludeNote)
	}

	// Why none of the selected users can be excluded, and what to do instead
	function __getExclusionRefusal(ids) {
		var tenant = membersPage.model
		var isSelf = tenant && ids.length === 1 && ids[0] === tenant.m_currentUserId
		if (isSelf && ids[0] === tenant.m_ownerId)
			return qsTr("You are the owner of the organization: transfer the ownership to another member before you leave it.")
		if (isSelf)
			return qsTr("To leave the organization yourself, open its page \"General\" and choose \"Leave organization\".")
		return qsTr("The owner, the creator of the organization, external users and you cannot be excluded here.")
	}

	// Asks once for the selected members; the selected invitations are revoked with them
	function confirmExcludeSelected(ids) {
		var names = []
		var invitationCount = 0
		for (var i = 0; i < ids.length; i++) {
			var item = membersPage.__findItemById(ids[i])
			names.push(item && item.name ? item.name : ids[i])
			if (ids[i].indexOf("inv_") === 0)
				invitationCount++
		}

		if (ids.length === 1 && invitationCount === 0) {
			membersPage.confirmExcludeMember(ids[0], names[0])
			return
		}

		if (ids.length === 1) {
			membersPage.confirmRevokeInvitation(ids[0].substring(4), names[0])
			return
		}

		var question = invitationCount === 0
			? qsTr("Exclude %1 members from this organization?").arg(ids.length)
			: qsTr("Exclude the selected members and revoke the selected invitations (%1)?").arg(ids.length)
		var nameList = names.slice(0, membersPage.__maxNamesInQuestion).join(", ")
		if (names.length > membersPage.__maxNamesInQuestion)
			nameList = qsTr("%1 and %2 more").arg(nameList).arg(names.length - membersPage.__maxNamesInQuestion)
		membersPage.__confirmExclusion(ids, qsTr("Exclude Members"), question + "\n" + nameList + "\n\n" + membersPage.__excludeNote)
	}

	function __confirmExclusion(ids, title, message) {
		if (!membersPage.__canExcludeMember)
			return

		ModalDialogManager.showConfirmationDialog(title, message, function(result) {
			if (result !== Enums.yes)
				return

			for (var i = 0; i < ids.length; i++)
				membersPage.removeItem(ids[i])
			if (membersPage.selectionManager)
				membersPage.selectionManager.clear()
		}, true)
	}

	function confirmRevokeInvitation(invitationId, userName) {
		ModalDialogManager.showConfirmationDialog(
			qsTr("Revoke Invitation"),
			qsTr("Are you sure you want to revoke the invitation of \"%1\"?").arg(userName),
			function(result) {
				if (result === Enums.yes && membersPage.apiClient)
					membersPage.apiClient.revokeInvitation(invitationId)
			}, true
		)
	}

	function confirmLeave() {
		ModalDialogManager.showConfirmationDialog(
			qsTr("Leave Organization"),
			qsTr("Are you sure you want to leave this organization? You lose access to its documents at once and come back only with a new invitation."),
			function(result) {
				if (result === Enums.yes && membersPage.apiClient) {
					var tid = membersPage.model ? membersPage.model.m_id : ""
					membersPage.apiClient.removeMember(tid, memberActionMenu.targetUserId)
				}
			}, true
		)
	}

	// The member whose permissions are being written, kept until the server answers
	property string __pendingPermissionsUserId: ""
	property var __pendingPermissions: []

	function applyMemberPermissions(userId, permissions) {
		var tid = membersPage.model ? membersPage.model.m_id : ""
		if (!userId || !tid || !membersPage.apiClient)
			return
		membersPage.__pendingPermissionsUserId = userId
		membersPage.__pendingPermissions = permissions
		membersPage.apiClient.setMemberOrganizationPermissionsByUser(tid, userId, permissions)
	}

	// The member whose permissions are shown in the dialog
	property var __permissionsMember: null

	function showMemberPermissions(memberData) {
		membersPage.__permissionsMember = memberData
		ModalDialogManager.openDialog(memberPermissionsDialogComp, {})
	}

	Component {
		id: memberPermissionsDialogComp

		Dialog {
			id: permissionsDialog
			title: qsTr("Organization Permissions") + " - " + (membersPage.__permissionsMember.name || membersPage.__permissionsMember.id || "")
			width: Math.min(ModalDialogManager.activeView.width - 2 * Style.marginXXL, Style.sizeHintXXXL)
			height: Math.max(Style.sizeHintM, Math.min(ModalDialogManager.activeView.height - 2 * Style.marginXXL, Style.sizeHintXXXL))
			backgroundColor: Style.baseColor
			// Open until the server has stored the permissions: a refusal does not cost the choice
			notClosingButtons: Enums.apply
			property bool isWaiting: false

			Component.onCompleted: {
				addButton(Enums.apply, qsTr("Apply"), false)
				addButton(Enums.cancel, qsTr("Cancel"), true)
			}

			onFinished: {
				if (buttonId !== Enums.apply || permissionsDialog.isWaiting)
					return

				permissionsDialog.isWaiting = true
				membersPage.applyMemberPermissions(membersPage.__permissionsMember.id, permissionsDialog.contentItem.getCheckedIds())
			}

			contentComp: Component {
				Item {
					id: permissionsContent
					width: permissionsDialog.width
					height: permissionsDialog.height - Style.controlHeightL - Style.controlHeightM - 2 * Style.marginL

					property bool isLoading: true
					property int checkedCount: 0

					function getCheckedIds() {
						return permissionsTable.getCheckedIds()
					}

					function showPermissions() {
						// Prefer the permissions of the member the server answered with; fall back to those of the list
						let permissions = membersPage.apiClient.memberOrganizationPermissions
						if (!permissions || permissions.length === 0)
							permissions = membersPage.__permissionsMember.organizationPermissions || []
						permissionsTable.rebuildFromFlatArray(membersPage.apiClient.organizationPermissions)
						permissionsTable.applySelection(permissions)
						permissionsContent.checkedCount = permissionsContent.getCheckedIds().length
						permissionsContent.isLoading = false
						permissionsDialog.setButtonEnabled(Enums.apply, true)
					}

					Component.onCompleted: {
						membersPage.apiClient.fetchOrganizationPermissions(membersPage.model.m_id, membersPage.__permissionsMember.id)
					}

					Connections {
						target: membersPage.apiClient

						function onOrganizationPermissionsReceived() {
							// A later answer does not replace the choice of the user
							if (permissionsContent.isLoading)
								permissionsContent.showPermissions()
						}

						function onMemberPermissionsUpdated() {
							if (permissionsDialog.isWaiting)
								permissionsDialog.finished(Enums.ok)
						}

						// The client tells the reason
						function onRequestFailed(message) {
							permissionsContent.isLoading = false
							permissionsDialog.isWaiting = false
						}
					}

					PermissionsTableView {
						id: permissionsTable
						objectName: "MemberPermissionsTable"
						anchors.left: parent.left
						anchors.right: parent.right
						anchors.top: parent.top
						anchors.bottom: checkedCountText.top
						anchors.leftMargin: Style.marginXL
						anchors.rightMargin: Style.marginXL
						controlPanelTopMargin: Style.marginL
						treeTopMargin: Style.marginS
						treeBottomMargin: Style.marginM

						onSelectionChanged: {
							permissionsContent.checkedCount = permissionsContent.getCheckedIds().length
						}
					}

					BaseText {
						id: checkedCountText
						anchors.left: parent.left
						anchors.bottom: parent.bottom
						anchors.leftMargin: Style.marginXL
						text: permissionsContent.checkedCount > 0
							? qsTr("%1 permission(s) selected").arg(permissionsContent.checkedCount)
							: qsTr("No permissions selected")
						font.pixelSize: Style.fontSizeS
						color: Style.inactiveTextColor
					}

					Loading {
						anchors.fill: parent
						visible: permissionsContent.isLoading || permissionsDialog.isWaiting
					}
				}
			}
		}
	}

	Connections {
		target: membersPage.apiClient
		function onOrganizationPermissionsReceived() {
			// The level Administrator comes with the tree
			membersPage.__redrawRows()
		}

		function onMemberPermissionsUpdated() {
			if (membersPage.__pendingPermissionsUserId !== "")
				membersProvider.reload()
			membersPage.__pendingPermissionsUserId = ""
			membersPage.__pendingPermissions = []
		}

		function onRequestFailed(message) {
			membersPage.__pendingPermissionsUserId = ""
			membersPage.__pendingPermissions = []
		}
	}

	// The rows are drawn again, as when the level Administrator becomes known
	function __redrawRows() {
		membersPage.__listItems = membersPage.__listItems.slice()
	}

	// Invites the chosen users that are neither members nor invited yet: only they are read, not the whole organization
	function inviteUsers(selectedItems) {
		var tenantId = membersPage.model ? (membersPage.model.m_id || "") : ""
		if (!membersPage.apiClient || tenantId === "" || selectedItems.length === 0)
			return

		var userIds = []
		for (var i = 0; i < selectedItems.length; i++)
			userIds.push(selectedItems[i].id)

		var request = {"text": "", "membersOnly": false, "userIds": userIds, "offset": 0, "count": userIds.length}
		membersPage.apiClient.fetchOrganizationMemberPage(tenantId, request, function(data, errorText) {
			if (!data) {
				PopupManager.addErrorMessage(errorText || qsTr("Could not load the members"), true)
				return
			}

			var knownIds = {}
			for (var r = 0; r < data.rows.length; r++)
				knownIds[data.rows[r].userId] = true

			var skippedNames = []
			for (var k = 0; k < userIds.length; k++) {
				if (knownIds[userIds[k]])
					skippedNames.push(selectedItems[k].name)
				else
					membersPage.apiClient.createInvitation(tenantId, userIds[k])
			}
			if (skippedNames.length > 0)
				PopupManager.addInfoMessage(qsTr("Already members or invited: %1").arg(skippedNames.join(", ")), true)
		})
	}

	Component.onCompleted: {
		if (membersPage.apiClient && membersPage.model) {
			var tid = membersPage.model.m_id
			membersPage.apiClient.fetchOrganizationPermissions(tid)
		}
	}

	// A change of the members, by this page or by others, reads the loaded rows again
	Connections {
		target: membersPage.apiClient
		function onMemberRemoved(userId) {
			membersProvider.reload()
		}
		function onInvitationCreated() {
			membersProvider.reload()
		}
		function onInvitationRevoked(invitationId) {
			membersProvider.reload()
		}
		function onInvitationResent(invitationId) {
			membersProvider.reload()
		}
		function onOwnershipTransferred() {
			membersProvider.reload()
		}
	}

	Connections {
		target: AuthorizationController
		function onTenantMembersChanged(tenantId) {
			if (membersPage.model && tenantId === membersPage.model.m_id)
				membersProvider.reload()
		}
	}

	// A user changed by another administrator, for example renamed; the membership stays as it was
	RemoteCollectionChangeListener {
		id: usersListener
		collectionId: membersProvider.hasRequested ? "Users" : ""
		currentUserId: AuthorizationController.getUserId()

		onChanged: {
			if (changeInfo && changeInfo.valid)
				membersProvider.reload()
		}
	}

	// --- Custom header buttons ---
	Component {
		id: memberHeaderButtonsComp

		Flow {
			id: headerButtonsRow
			width: Math.min(membersPage.commandsLineWidth(headerButtonsRow), membersPage.contentWidth)
			spacing: Style.marginL
			visible: membersPage.__canCreateMember
				|| membersPage.__canInviteMember
				|| membersPage.__canEditMember
				|| membersPage.__canExcludeMember

			Text {
				text: qsTr("Exclude")
				width: Math.min(implicitWidth, membersPage.contentWidth)
				elide: Text.ElideRight
				font.pixelSize: Style.fontSizeM
				font.bold: true
				visible: membersPage.__canExcludeMember
				color: membersPage.selectionManager && membersPage.selectionManager.selectedIds.length > 0 ? Style.errorColor : Style.inactiveTextColor
				opacity: membersPage.selectionManager && membersPage.selectionManager.selectedIds.length > 0 ? 1.0 : 0.5

				ClickArea {
					anchors.fill: parent
					anchors.margins: -Style.spacingXS
					enabled: membersPage.__canExcludeMember
						&& membersPage.selectionManager
						&& membersPage.selectionManager.selectedIds.length > 0
					onClicked: {
						if (!membersPage.__canExcludeMember)
							return

						// The owner, the creator and the current user are not excluded by others; an external user is no member
						var tenant = membersPage.model
						var ids = []
						var selectedIds = membersPage.selectionManager.selectedIds
						for (var k = 0; k < selectedIds.length; k++) {
							var selectedId = selectedIds[k]
							if (tenant && (selectedId === tenant.m_ownerId || selectedId === tenant.m_creatorId || selectedId === tenant.m_currentUserId))
								continue
							if (membersPage.__isExternalUser(selectedId))
								continue
							ids.push(selectedId)
						}
						if (ids.length === 0) {
							PopupManager.addInfoMessage(membersPage.__getExclusionRefusal(selectedIds), true)
							return
						}

						membersPage.confirmExcludeSelected(ids)
					}
				}
			}

			Text {
				text: qsTr("Edit")
				width: Math.min(implicitWidth, membersPage.contentWidth)
				elide: Text.ElideRight
				font.pixelSize: Style.fontSizeM
				font.bold: true
				visible: membersPage.__canEditMember
				color: membersPage.selectionManager && membersPage.selectionManager.selectedIds.length === 1 && membersPage.selectionManager.selectedIds[0].indexOf("inv_") !== 0 ? Style.linkColor : Style.inactiveTextColor
				opacity: membersPage.selectionManager && membersPage.selectionManager.selectedIds.length === 1 && membersPage.selectionManager.selectedIds[0].indexOf("inv_") !== 0 ? 1.0 : 0.5

				ClickArea {
					anchors.fill: parent
					anchors.margins: -Style.spacingXS
					enabled: membersPage.__canEditMember
						&& membersPage.selectionManager
						&& membersPage.selectionManager.selectedIds.length === 1
						&& membersPage.selectionManager.selectedIds[0].indexOf("inv_") !== 0
					onClicked: {
						if (!membersPage.__canEditMember)
							return

						var selId = membersPage.selectionManager.selectedIds[0]
						var item = membersPage.__findItemById(selId)
						if (item)
							membersPage.openEdit(selId, item.title, "")
					}
				}
			}

			Text {
				text: "+ " + qsTr("Create User")
				width: Math.min(implicitWidth, membersPage.contentWidth)
				elide: Text.ElideRight
				font.pixelSize: Style.fontSizeM
				font.bold: true
				visible: membersPage.__canCreateMember
				color: membersPage.__canCreateMember ? Style.linkColor : Style.inactiveTextColor

				ClickArea {
					anchors.fill: parent
					anchors.margins: -Style.spacingXS
					enabled: membersPage.__canCreateMember
					onClicked: {
						membersPage.createUser(false)
					}
				}
			}

			Text {
				text: "+ " + qsTr("Create External User")
				width: Math.min(implicitWidth, membersPage.contentWidth)
				elide: Text.ElideRight
				font.pixelSize: Style.fontSizeM
				font.bold: true
				visible: membersPage.__canCreateMember
				color: membersPage.__canCreateMember ? Style.linkColor : Style.inactiveTextColor

				ClickArea {
					anchors.fill: parent
					anchors.margins: -Style.spacingXS
					enabled: membersPage.__canCreateMember
					onClicked: {
						membersPage.createUser(true)
					}
				}
			}

			Text {
				id: inviteMemberBtn
				text: "+ " + qsTr("Create Invitation")
				width: Math.min(implicitWidth, membersPage.contentWidth)
				elide: Text.ElideRight
				font.pixelSize: Style.fontSizeM
				font.bold: true
				visible: membersPage.__canInviteMember
				color: membersPage.__canInviteMember ? Style.linkColor : Style.inactiveTextColor

				ClickArea {
					anchors.fill: parent
					anchors.margins: -Style.spacingXS
					enabled: membersPage.__canInviteMember
					onClicked: {
						if (!membersPage.__canInviteMember)
							return

						// The server offers no members; who is invited already is checked when the invitations go
						var point = inviteMemberBtn.mapToItem(null, 0, inviteMemberBtn.height)
						ModalDialogManager.openDialog(membersSelectPopupComp, {
														  "x": point.x,
														  "y": point.y
													  })
					}
				}
			}
		}
	}

	// --- Rows of the members table ---
	function __isOwnerOrCreator(userId) {
		var tenant = membersPage.model
		return tenant ? (userId === tenant.m_ownerId || (tenant.m_creatorId !== "" && userId === tenant.m_creatorId)) : false
	}

	function __isCurrentUser(userId) {
		var tenant = membersPage.model
		return tenant ? (tenant.m_currentUserId !== "" && userId === tenant.m_currentUserId) : false
	}

	function __invitationStatus(invitation) {
		if (membersPage.stateManager && membersPage.stateManager.isInvitationExpired(invitation.expiresAt))
			return "Expired"
		if (invitation.status === "revoked" || invitation.status === "Revoked")
			return "Revoked"
		return "Pending"
	}

	// A list from C++ or from another object is no JS array: Array.isArray and indexOf are not to be relied on
	function __toList(value) {
		var list = []
		var count = value ? (value.length || 0) : 0
		for (var i = 0; i < count; i++)
			list.push(value[i])
		return list
	}

	function __isSamePermissions(left, right) {
		if (left.length !== right.length)
			return false
		for (var i = 0; i < left.length; i++) {
			if (right.indexOf(left[i]) < 0)
				return false
		}
		return true
	}

	// Owner, Creator, Administrator, Member or Special; empty when the permissions of the members are not given
	function memberLevel(data) {
		var userId = data.id || ""
		var tenant = membersPage.model
		if (tenant && userId === tenant.m_ownerId)
			return "Owner"
		if (tenant && tenant.m_creatorId !== "" && userId === tenant.m_creatorId)
			return "Creator"
		if (!membersPage.stateManager || !membersPage.stateManager.canViewOrganizationPermissions)
			return ""
		var permissions = membersPage.__toList(data.organizationPermissions)
		if (permissions.length === 0)
			return "Member"
		var administratorPermissions = membersPage.__toList(membersPage.apiClient ? membersPage.apiClient.administratorOrganizationPermissions : [])
		if (membersPage.__isSamePermissions(permissions, administratorPermissions))
			return "Administrator"
		return "Special"
	}

	function memberLevelText(level) {
		if (level === "Owner")
			return qsTr("Owner")
		if (level === "Creator")
			return qsTr("Creator")
		if (level === "Administrator")
			return qsTr("Administrator")
		if (level === "Special")
			return qsTr("Special permissions")
		return qsTr("Member")
	}

	function createRow(item) {
		var data = item.sourceData || item
		var tenant = membersPage.model
		var row = {}
		row.kind = item.kind || "member"
		row.name = item.title || ""
		if (row.kind === "invitation") {
			var status = membersPage.__invitationStatus(data)
			row.role = qsTr("Invited")
			row.status = qsTr("Pending")
			if (status === "Expired")
				row.status = qsTr("Expired")
			else if (status === "Revoked")
				row.status = qsTr("Revoked")
			row.details = membersPage.stateManager
				? membersPage.stateManager.formatInvitationInfo(data.invitedByName || data.invitedByUserId || "", data.expiresAt || "")
				: ""
			return row
		}

		// Created by the organization, but no member of it
		if (row.kind === "external") {
			row.role = qsTr("External user")
			row.status = qsTr("Not a member")
			row.details = qsTr("Created by the organization")
			return row
		}

		var userId = data.id || ""
		var level = membersPage.memberLevel(data)
		row.role = membersPage.memberLevelText(level)
		row.status = qsTr("Active")
		var details = []
		if (membersPage.__isCurrentUser(userId))
			details.push(qsTr("You"))
		if (level === "Special")
			details.push(qsTr("%1 organization permission(s)").arg(membersPage.__toList(data.organizationPermissions).length))
		row.details = details.join(" · ")
		return row
	}

	// A double-clicked member opens the user; an invitation is not a document
	function openItem(itemId) {
		if (itemId.indexOf("inv_") === 0)
			return
		if (!membersPage.stateManager || !membersPage.stateManager.canChangeOrganizationMember)
			return
		var item = membersPage.__findItemById(itemId)
		if (item)
			membersPage.openEdit(itemId, item.title || itemId, "")
	}

	function __memberMenuItems(userId) {
		var items = []
		var isOwnerOrCreator = membersPage.__isOwnerOrCreator(userId)
		if (isOwnerOrCreator)
			return items
		var stateManager = membersPage.stateManager
		if (membersPage.__isCurrentUser(userId)) {
			items.push("leave")
			return items
		}
		if (stateManager && stateManager.canEditOrganizationMemberPermissions) {
			var level = membersPage.memberLevel(membersPage.__findMemberData(userId))
			var administratorPermissions = membersPage.apiClient ? (membersPage.apiClient.administratorOrganizationPermissions || []) : []
			if (level !== "Administrator" && administratorPermissions.length > 0)
				items.push("makeAdministrator")
			if (level !== "Member")
				items.push("makeMember")
			items.push("managePermissions")
		}
		if (stateManager && stateManager.canExcludeOrganizationMember)
			items.push("remove")
		if (stateManager && stateManager.isOwner)
			items.push("transfer")
		return items
	}

	function __findMemberData(userId) {
		var item = membersPage.__findItemById(userId)
		return item ? (item.sourceData || item) : {"id": userId}
	}

	function __invitationMenuItems(invitation) {
		var items = []
		if (membersPage.__invitationStatus(invitation) !== "Pending")
			return items
		var stateManager = membersPage.stateManager
		// Who may invite may also take an invitation back
		if (stateManager && stateManager.canInviteOrganizationMember) {
			items.push({ text: qsTr("Resend Invitation"), action: "resend" })
			items.push({ text: qsTr("Revoke Invitation"), action: "revoke" })
		}
		return items
	}

	function hasRowActions(itemId) {
		var item = membersPage.__findItemById(itemId)
		if (!item)
			return false
		var data = item.sourceData || item
		if (item.kind === "invitation")
			return membersPage.__invitationMenuItems(data).length > 0
		// The commands of the members do not apply to an external user
		if (item.kind === "external")
			return false
		return membersPage.__memberMenuItems(data.id || "").length > 0
	}

	function showRowActions(itemId, menuX, menuY) {
		var item = membersPage.__findItemById(itemId)
		if (!item)
			return
		var data = item.sourceData || item
		if (item.kind === "invitation") {
			var inviteItems = membersPage.__invitationMenuItems(data)
			if (inviteItems.length === 0)
				return
			inviteActionMenu.menuItems = inviteItems
			inviteActionMenu.targetInvitationId = data.id || ""
			inviteActionMenu.targetUserName = data.userName || data.userId || ""
			inviteActionContextModel.fillModel()
			ModalDialogManager.openDialog(inviteActionPopupComp, {
				"x": menuX,
				"y": menuY,
				"model": inviteActionContextModel
			})
			return
		}
		if (item.kind === "external")
			return

		var actions = membersPage.__memberMenuItems(data.id || "")
		if (actions.length === 0)
			return
		memberActionMenu.targetUserId = data.id || ""
		memberActionMenu.targetUserName = data.name || data.id || ""
		memberActionMenu.showMakeAdministrator = actions.indexOf("makeAdministrator") >= 0
		memberActionMenu.showMakeMember = actions.indexOf("makeMember") >= 0
		memberActionMenu.showManagePermissions = actions.indexOf("managePermissions") >= 0
		memberActionMenu.showExclude = actions.indexOf("remove") >= 0
		memberActionMenu.showTransfer = actions.indexOf("transfer") >= 0
		memberActionMenu.showLeave = actions.indexOf("leave") >= 0
		memberActionContextModel.fillModel()
		ModalDialogManager.openDialog(memberActionPopupComp, {
			"x": menuX,
			"y": menuY,
			"model": memberActionContextModel
		})
	}

	Component {
		id: memberActionsCellComp

		TableCellDelegateBase {
			id: actionsCell

			readonly property string itemId: actionsCell.getRowData() ? (actionsCell.getRowData().id || "") : ""

			ToolButton {
				id: actionsButton
				visible: actionsCell.itemId !== "" && membersPage.hasRowActions(actionsCell.itemId)
				// Only the selected row has a Tab stop: the arrow keys move the selection
				activeFocusOnTab: actionsCell.rowDelegate !== null && actionsCell.rowDelegate.selected
				anchors.centerIn: parent
				tooltipText: qsTr("Actions")
				iconSource: "qrc:/" + Style.getIconPath("Icons/More", Icon.State.On, Icon.Mode.Normal)
				decorator: Component {
					ToolButtonDecorator {
						color: "transparent"
						icon.width: Style.iconSizeXS
					}
				}

				onClicked: {
					var point = actionsButton.mapToItem(null, 0, actionsButton.height)
					membersPage.showRowActions(actionsCell.itemId, point.x, point.y)
				}
			}
		}
	}

	ListModel {
		id: memberActionContextModel

		function fillModel(){
			memberActionContextModel.clear()

			if (memberActionMenu.showMakeAdministrator)
				memberActionContextModel.append({"id": "MakeAdministrator", "name": qsTr("Make Administrator"), "icon": "", "isEnabled": true})
			if (memberActionMenu.showMakeMember)
				memberActionContextModel.append({"id": "MakeMember", "name": qsTr("Make Member"), "icon": "", "isEnabled": true})
			if (memberActionMenu.showManagePermissions)
				memberActionContextModel.append({"id": "ManagePermissions", "name": qsTr("Permissions in Detail..."), "icon": "", "isEnabled": true})

			if (memberActionMenu.showExclude || memberActionMenu.showTransfer || memberActionMenu.showLeave) {
				if (memberActionContextModel.count > 0)
					memberActionContextModel.append({"id": "", "name": "", "icon": ""})

				if (memberActionMenu.showExclude)
					memberActionContextModel.append({"id": "Exclude", "name": qsTr("Exclude from Organization"), "icon": "", "isEnabled": true})
				if (memberActionMenu.showTransfer)
					memberActionContextModel.append({"id": "Transfer", "name": qsTr("Transfer Ownership"), "icon": "", "isEnabled": true})
				if (memberActionMenu.showLeave)
					memberActionContextModel.append({"id": "Leave", "name": qsTr("Leave Organization"), "icon": "", "isEnabled": true})
			}
		}
	}

	Component {
		id: memberActionPopupComp

		PopupMenuDialog {
			id: memberActionPopupDialog
			onFinished: {
				if (commandId === "MakeAdministrator") {
					membersPage.applyMemberPermissions(memberActionMenu.targetUserId, membersPage.apiClient ? (membersPage.apiClient.administratorOrganizationPermissions || []) : [])
				}
				else if (commandId === "MakeMember") {
					membersPage.applyMemberPermissions(memberActionMenu.targetUserId, [])
				}
				else if (commandId === "ManagePermissions") {
					var item = membersPage.__findItemById(memberActionMenu.targetUserId)
					if (item)
						membersPage.showMemberPermissions(item.sourceData || item)
				}
				else if (commandId === "Exclude") {
					membersPage.confirmExcludeMember(memberActionMenu.targetUserId, memberActionMenu.targetUserName)
				}
				else if (commandId === "Transfer") {
					if (membersPage.stateManager && membersPage.stateManager.isOwner)
						membersPage.confirmTransferOwnership()
				}
				else if (commandId === "Leave") {
					membersPage.confirmLeave()
				}
			}
		}
	}

	ListModel {
		id: inviteActionContextModel

		function fillModel(){
			inviteActionContextModel.clear()
			for (var i = 0; i < inviteActionMenu.menuItems.length; i++) {
				var item = inviteActionMenu.menuItems[i]
				if (!item)
					continue
				inviteActionContextModel.append({"id": item.action || "", "name": item.text || "", "icon": "", "isEnabled": true})
			}
		}
	}

	Component {
		id: inviteActionPopupComp

		PopupMenuDialog {
			id: inviteActionPopupDialog
			onFinished: {
				if (commandId === "resend" && membersPage.apiClient && membersPage.stateManager && membersPage.stateManager.canInviteOrganizationMember)
					membersPage.apiClient.resendInvitation(inviteActionMenu.targetInvitationId)
				else if (commandId === "revoke" && membersPage.apiClient && membersPage.stateManager && membersPage.stateManager.canInviteOrganizationMember)
					membersPage.confirmRevokeInvitation(inviteActionMenu.targetInvitationId, inviteActionMenu.targetUserName)
			}
		}
	}

	// --- Menus ---
	Menu {
		id: memberActionMenu
		property string targetUserId: ""
		property string targetUserName: ""
		property bool showMakeAdministrator: false
		property bool showMakeMember: false
		property bool showManagePermissions: false
		property bool showExclude: false
		property bool showTransfer: false
		property bool showLeave: false

		closePolicy: Enums.popupCloseOnEscape | Enums.popupCloseOnPressOutside

		MenuItem {
			text: qsTr("Exclude from Organization")
			visible: memberActionMenu.showExclude
			height: visible ? implicitHeight : 0
			onTriggered: {
				membersPage.confirmExcludeMember(memberActionMenu.targetUserId, memberActionMenu.targetUserName)
			}
		}

		MenuItem {
			text: qsTr("Transfer Ownership")
			visible: memberActionMenu.showTransfer
			height: visible ? implicitHeight : 0
			onTriggered: {
				membersPage.confirmTransferOwnership()
			}
		}

		MenuItem {
			text: qsTr("Leave Organization")
			visible: memberActionMenu.showLeave
			height: visible ? implicitHeight : 0
			onTriggered: {
				membersPage.confirmLeave()
			}
		}
	}

	Menu {
		id: inviteActionMenu
		property var menuItems: []
		property string targetInvitationId: ""
		property string targetUserName: ""

		Instantiator {
			model: inviteActionMenu.menuItems
			delegate: MenuItem {
				text: modelData.text || ""
				onTriggered: {
					var action = modelData.action
					if (action === "resend" && membersPage.apiClient)
						membersPage.apiClient.resendInvitation(inviteActionMenu.targetInvitationId)
					else if (action === "revoke" && membersPage.apiClient)
						membersPage.confirmRevokeInvitation(inviteActionMenu.targetInvitationId, inviteActionMenu.targetUserName)
				}
			}
			onObjectAdded: inviteActionMenu.insertItem(index, object)
			onObjectRemoved: inviteActionMenu.removeItem(object)
		}
	}

	// --- Invite-user popup ---
	Component {
		id: membersSelectPopupComp

		FilterableSelectPopup {
			id: invitePopup
			dataProvider: membersPage.apiClient ? membersPage.apiClient.invitableUsersListDataProvider : null

			itemWidth: Style.sizeHintXS
			showCheckBox: true
			showSelectedGroup: true
			filterPlaceholder: qsTr("Type or choose a user to invite")

			// Users ticked in the popup; the invitations go only on the Invite button
			property var newSelection: []

			footerComponent: Component {
				Item {
					height: inviteButton.height

					// The popup's keyboard reaches the Invite button after the list
					property Item keyboardItem: inviteButton

					Button {
						id: inviteButton
						anchors.right: parent.right
						text: qsTr("Invite (%1)").arg(invitePopup.newSelection.length)
						variant: "primary"
						enabled: invitePopup.newSelection.length > 0
						onClicked: {
							membersPage.inviteUsers(invitePopup.newSelection)
							invitePopup.closePopup()
						}
					}
				}
			}

			onSelectionChanged: {
				var arr = []
				for (var i = 0; i < selectedIds.length; i++) {
					var selId = selectedIds[i]
					if (preselectedIds.indexOf(selId) >= 0)
						continue
					var selName = dataProvider ? dataProvider.getSelectedItemText(selId) : ""
					if (!selName)
						selName = selId
					arr.push({id: selId, name: selName})
				}
				invitePopup.newSelection = arr
			}
		}
	}
}
