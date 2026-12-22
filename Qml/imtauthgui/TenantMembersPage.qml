// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcolgui 1.0
import imtcontrols 1.0
import imtgui 1.0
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
	columnNames: [qsTr("Name"), qsTr("Access level"), qsTr("Status"), qsTr("Details"), ""]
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
		ModalDialogManager.showConfirmationDialog(
			qsTr("Transfer Ownership"),
			qsTr("Transfer the ownership of the organization to \"%1\"? The owner holds every permission of the organization, and only the owner can give the ownership back.").arg(memberActionMenu.targetUserName),
			function(result) {
				if (result === Enums.yes && membersPage.apiClient) {
					var tid = membersPage.model ? membersPage.model.m_id : ""
					membersPage.apiClient.transferOwnership(tid, memberActionMenu.targetUserId)
				}
			}
		)
	}

	// Declared on the page: a callback declared inside the popup component loses the page on the web
	function confirmExcludeMember(userId, userName) {
		if (!membersPage.stateManager || !membersPage.stateManager.canExcludeOrganizationMember)
			return

		ModalDialogManager.showConfirmationDialog(
			qsTr("Exclude Member"),
			qsTr("Are you sure you want to exclude \"%1\" from this organization?").arg(userName),
			function(result) {
				if (result === Enums.yes && membersPage.apiClient) {
					var tid = membersPage.model ? membersPage.model.m_id : ""
					membersPage.apiClient.removeMember(tid, userId)
				}
			}
		)
	}

	function confirmRevokeInvitation(invitationId, userName) {
		ModalDialogManager.showConfirmationDialog(
			qsTr("Revoke Invitation"),
			qsTr("Are you sure you want to revoke the invitation of \"%1\"?").arg(userName),
			function(result) {
				if (result === Enums.yes && membersPage.apiClient)
					membersPage.apiClient.revokeInvitation(invitationId)
			}
		)
	}

	function confirmLeave() {
		ModalDialogManager.showConfirmationDialog(
			qsTr("Leave Organization"),
			qsTr("Are you sure you want to leave this organization? You will lose access to it."),
			function(result) {
				if (result === Enums.yes && membersPage.apiClient) {
					var tid = membersPage.model ? membersPage.model.m_id : ""
					membersPage.apiClient.removeMember(tid, memberActionMenu.targetUserId)
				}
			}
		)
	}

	// The member whose permissions are being written, kept until the server answers
	property string __pendingPermissionsUserId: ""
	property string __pendingPermissionsUserName: ""
	property var __pendingPermissions: []

	function applyMemberPermissions(userId, permissions, userName) {
		var tid = membersPage.model ? membersPage.model.m_id : ""
		if (!userId || !tid || !membersPage.apiClient)
			return
		membersPage.__pendingPermissionsUserId = userId
		membersPage.__pendingPermissionsUserName = userName || ""
		membersPage.__pendingPermissions = permissions
		membersPage.apiClient.setMemberOrganizationPermissionsByUser(tid, userId, permissions)
	}

	// A level changes the permissions of the member at once: what it gives or takes is said before
	function confirmMakeAdministrator(userId, userName) {
		var permissions = membersPage.apiClient ? membersPage.__toList(membersPage.apiClient.administratorOrganizationPermissions) : []
		if (permissions.length === 0)
			return
		ModalDialogManager.showConfirmationDialog(
			qsTr("Make Administrator"),
			qsTr("\"%1\" gets the %2 permission(s) of an administrator of the organization. The change applies at once.").arg(userName).arg(permissions.length),
			function(result) {
				if (result === Enums.yes)
					membersPage.applyMemberPermissions(userId, permissions, userName)
			}
		)
	}

	function confirmMakeMember(userId, userName) {
		var current = membersPage.__toList(membersPage.__findMemberData(userId).organizationPermissions)
		ModalDialogManager.showConfirmationDialog(
			qsTr("Make Member"),
			qsTr("\"%1\" loses the %2 permission(s) of the organization given to it. The permissions of its roles and groups stay. The change applies at once.").arg(userName).arg(current.length),
			function(result) {
				if (result === Enums.yes)
					membersPage.applyMemberPermissions(userId, [], userName)
			},
			false,
			true
		)
	}

	function showMemberOrgPermissionsPopup(memberData) {
		orgPermsPopup.currentMember = memberData
		orgPermsPopup.__checkedCount = 0
		permsLoading.start()
		orgPermsPopup.open()
		var tid = membersPage.model ? membersPage.model.m_id : ""
		var uid = memberData ? (memberData.id || "") : ""
		if (membersPage.apiClient && tid) {
			membersPage.apiClient.fetchOrganizationPermissions(tid, uid)
		}
	}

	Popup {
		id: orgPermsPopup
		parent: ModalDialogManager.activeView
		modal: true
		dim: true
		// Without a dialog view yet the popup has no parent to measure
		width: parent ? Math.min(Style.sizeHintXXXL, Math.round(parent.width * 0.8)) : 0
		height: parent ? Math.min(Style.sizeHintXXXL, Math.round(parent.height * 0.8)) : 0
		x: parent ? Math.round((parent.width - width) / 2) : 0
		y: parent ? Math.round((parent.height - height) / 2) : 0
		padding: 0
		// A press beside the popup would drop the ticked permissions unseen: it closes by Cancel or Escape only
		closePolicy: Enums.popupCloseOnEscape

		property var currentMember: null
		property int __checkedCount: 0

		background: Rectangle {
			color: Style.baseColor
			border.color: Style.borderColor
			border.width: 1
			radius: Style.radiusM
		}

		Item {
			anchors.fill: parent
			anchors.margins: 1

			// ─── Header ─────────────────────────────────────────────
			Rectangle {
				id: permsHeader
				anchors.top: parent.top
				anchors.left: parent.left
				anchors.right: parent.right
				height: 62
				color: Style.alternateBaseColor
				radius: Style.radiusM

				// Square off bottom corners so the color fills edge-to-edge
				Rectangle {
					anchors.bottom: parent.bottom
					anchors.left: parent.left
					anchors.right: parent.right
					height: Style.radiusM
					color: parent.color
				}

				Row {
					anchors.verticalCenter: parent.verticalCenter
					anchors.left: parent.left
					anchors.right: parent.right
					anchors.leftMargin: Style.marginM
					anchors.rightMargin: Style.marginM
					spacing: Style.marginM

					Rectangle {
						width: Style.iconSizeL
						height: Style.iconSizeL
						radius: width / 2
						color: Style.neutralSubtleColor
						anchors.verticalCenter: parent.verticalCenter

						BaseText {
							anchors.centerIn: parent
							text: orgPermsPopup.currentMember
								? ((orgPermsPopup.currentMember.name || orgPermsPopup.currentMember.id || "").charAt(0).toUpperCase() || "?")
								: "?"
							font.bold: true
							font.pixelSize: Style.fontSizeM
							color: Style.textColor
						}
					}

					Column {
						anchors.verticalCenter: parent.verticalCenter
						spacing: 2

						BaseText {
							text: qsTr("Organization Permissions")
							font.pixelSize: Style.fontSizeL
							font.bold: true
							color: Style.textColor
						}

						BaseText {
							text: orgPermsPopup.currentMember
								? (orgPermsPopup.currentMember.name || orgPermsPopup.currentMember.id || "")
								: ""
							font.pixelSize: Style.fontSizeS
							color: Style.inactiveTextColor
						}
					}
				}
			}

			// ─── Permissions tree ────────────────────────────────────
			// Always visible — delegates build while Loading covers the area,
			// so when Loading stops the tree is already fully rendered.
			PermissionsTableView {
				id: orgPermsTable
				anchors.top: permsHeader.bottom
				anchors.left: parent.left
				anchors.right: parent.right
				anchors.bottom: permsFooter.top
				anchors.leftMargin: Style.marginM
				anchors.rightMargin: Style.marginM
				showControlPanel: true
				controlPanelTopMargin: Style.marginM
				treeTopMargin: Style.marginS
				treeBottomMargin: Style.marginXS

				onSelectionChanged: {
					orgPermsPopup.__checkedCount = getCheckedIds().length
				}
			}

			// ─── Loading overlay ─────────────────────────────────────
			Loading {
				id: permsLoading
				anchors.top: permsHeader.bottom
				anchors.left: parent.left
				anchors.right: parent.right
				anchors.bottom: permsFooter.top
				visible: false
				background.color: Style.baseColor
			}

			// ─── Footer ──────────────────────────────────────────────
			Rectangle {
				id: permsFooter
				anchors.bottom: parent.bottom
				anchors.left: parent.left
				anchors.right: parent.right
				height: Style.controlHeightM + 2 * Style.marginM
				color: Style.alternateBaseColor
				radius: Style.radiusM

				// Square off top corners
				Rectangle {
					anchors.top: parent.top
					anchors.left: parent.left
					anchors.right: parent.right
					height: Style.radiusM
					color: parent.color
				}

				BaseText {
					anchors.left: parent.left
					anchors.leftMargin: Style.marginM
					anchors.verticalCenter: parent.verticalCenter
					text: orgPermsPopup.__checkedCount > 0
						? qsTr("%1 permission(s) selected").arg(orgPermsPopup.__checkedCount)
						: qsTr("No permissions selected")
					font.pixelSize: Style.fontSizeS
					color: Style.inactiveTextColor
				}

				Row {
					anchors.right: parent.right
					anchors.rightMargin: Style.marginM
					anchors.verticalCenter: parent.verticalCenter
					spacing: Style.marginL

					Button {
						id: cancelBtn
						anchors.verticalCenter: parent.verticalCenter
						text: qsTr("Cancel")
						onClicked: orgPermsPopup.close()
					}

					Button {
						id: applyBtnRect
						anchors.verticalCenter: parent.verticalCenter
						text: qsTr("Apply")
						variant: "primary"
						onClicked: {
							var selected = orgPermsTable.getCheckedIds ? orgPermsTable.getCheckedIds() : []
							var uid = orgPermsPopup.currentMember ? orgPermsPopup.currentMember.id : ""
							var uname = orgPermsPopup.currentMember ? (orgPermsPopup.currentMember.name || "") : ""
							membersPage.applyMemberPermissions(uid, selected, uname)
							orgPermsPopup.close()
						}
					}
				}
			}
		}
	}

	Connections {
		target: membersPage.apiClient
		function onOrganizationPermissionsReceived() {
			if (orgPermsPopup.opened && orgPermsPopup.currentMember && orgPermsTable) {
				var tree = membersPage.apiClient ? membersPage.apiClient.organizationPermissions : []
				orgPermsTable.rebuildFromFlatArray(tree)
				// Prefer server-fresh member permissions from response; fall back to locally cached
				var serverPerms = membersPage.apiClient ? membersPage.apiClient.memberOrganizationPermissions : []
				var cur = (serverPerms && serverPerms.length > 0)
					? serverPerms
					: (orgPermsPopup.currentMember.organizationPermissions || [])
				orgPermsTable.applySelection(cur)
				orgPermsPopup.__checkedCount = orgPermsTable.getCheckedIds().length
				permsLoading.stop()
			}
			// The level Administrator comes with the tree
			membersPage.__redrawRows()
		}

		function onMemberPermissionsUpdated() {
			if (membersPage.__pendingPermissionsUserId !== "") {
				membersProvider.reload()
				var name = membersPage.__pendingPermissionsUserName
				PopupManager.addSuccessMessage(name !== "" ? qsTr("The permissions of \"%1\" were saved").arg(name) : qsTr("The permissions were saved"), true)
			}
			membersPage.__pendingPermissionsUserId = ""
			membersPage.__pendingPermissionsUserName = ""
			membersPage.__pendingPermissions = []
		}

		function onRequestFailed(message) {
			permsLoading.stop()
			membersPage.__pendingPermissionsUserId = ""
			membersPage.__pendingPermissionsUserName = ""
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

			var skippedCount = 0
			for (var k = 0; k < userIds.length; k++) {
				if (knownIds[userIds[k]])
					skippedCount++
				else
					membersPage.apiClient.createInvitation(tenantId, userIds[k])
			}
			if (skippedCount > 0)
				PopupManager.addInfoMessage(qsTr("%1 of the chosen users are already members or invited.").arg(skippedCount), true)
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
			PopupManager.addSuccessMessage(qsTr("The invitation was sent again"), true)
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

				MouseArea {
					anchors.fill: parent
					hoverEnabled: true
					cursorShape: membersPage.__canExcludeMember
						&& membersPage.selectionManager
						&& membersPage.selectionManager.selectedIds.length > 0 ? Qt.PointingHandCursor : Qt.ArrowCursor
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
							PopupManager.addInfoMessage(qsTr("The owner, the creator of the organization, external users and you cannot be excluded here."), true)
							return
						}

						ModalDialogManager.showConfirmationDialog(
									qsTr("Exclude Members"),
									qsTr("Are you sure you want to exclude %1 selected member(s) from this organization?").arg(ids.length),
									function(result) {
										if (result === Enums.yes) {
											for (var i = 0; i < ids.length; i++)
												membersPage.removeItem(ids[i])
											membersPage.selectionManager.clear()
										}
									}
									)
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

				MouseArea {
					anchors.fill: parent
					hoverEnabled: true
					cursorShape: membersPage.__canEditMember
						&& membersPage.selectionManager
						&& membersPage.selectionManager.selectedIds.length === 1
						&& membersPage.selectionManager.selectedIds[0].indexOf("inv_") !== 0 ? Qt.PointingHandCursor : Qt.ArrowCursor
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

				MouseArea {
					anchors.fill: parent
					hoverEnabled: true
					cursorShape: membersPage.__canCreateMember ? Qt.PointingHandCursor : Qt.ArrowCursor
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

				MouseArea {
					anchors.fill: parent
					hoverEnabled: true
					cursorShape: membersPage.__canCreateMember ? Qt.PointingHandCursor : Qt.ArrowCursor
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

				MouseArea {
					anchors.fill: parent
					hoverEnabled: true
					cursorShape: membersPage.__canInviteMember ? Qt.PointingHandCursor : Qt.ArrowCursor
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
					membersPage.confirmMakeAdministrator(memberActionMenu.targetUserId, memberActionMenu.targetUserName)
				}
				else if (commandId === "MakeMember") {
					membersPage.confirmMakeMember(memberActionMenu.targetUserId, memberActionMenu.targetUserName)
				}
				else if (commandId === "ManagePermissions") {
					var item = membersPage.__findItemById(memberActionMenu.targetUserId)
					if (item)
						membersPage.showMemberOrgPermissionsPopup(item.sourceData || item)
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

	// --- The row the menu was opened for ---
	QtObject {
		id: memberActionMenu
		property string targetUserId: ""
		property string targetUserName: ""
		property bool showMakeAdministrator: false
		property bool showMakeMember: false
		property bool showManagePermissions: false
		property bool showExclude: false
		property bool showTransfer: false
		property bool showLeave: false
	}

	QtObject {
		id: inviteActionMenu
		property var menuItems: []
		property string targetInvitationId: ""
		property string targetUserName: ""
	}

	// --- Invite-user popup ---
	Component {
		id: membersSelectPopupComp

		FilterableSelectPopup {
			id: invitePopup
			dataProvider: membersPage.apiClient ? membersPage.apiClient.invitableUsersListDataProvider : null

			itemWidth: 280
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
