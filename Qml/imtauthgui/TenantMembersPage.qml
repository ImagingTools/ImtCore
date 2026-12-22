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
			qsTr("Transfer the ownership of the organization to \"%1\"? You stay a member with your permissions, but the rights of the owner go: only the new owner can give the ownership back or remove the organization.").arg(memberActionMenu.targetUserName),
			function(result) {
				if (result === Enums.yes && membersPage.apiClient) {
					var tid = membersPage.model ? membersPage.model.m_id : ""
					membersPage.apiClient.transferOwnership(tid, memberActionMenu.targetUserId)
				}
			},
			false,
			true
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

	// tenantId: the organization the permissions were chosen in, the shown one when it is left out. True when the change was sent
	function applyMemberPermissions(userId, permissions, userName, tenantId) {
		var tid = tenantId || (membersPage.model ? membersPage.model.m_id : "")
		if (!userId || !tid || !membersPage.apiClient)
			return false
		// The client keeps one change on its way: a second one would give its permissions to the first member
		if (membersPage.__pendingPermissionsUserId !== "") {
			PopupManager.addWarningMessage(qsTr("The permissions of another member are being saved. Try again in a moment."), true)
			return false
		}
		membersPage.__pendingPermissionsUserId = userId
		membersPage.__pendingPermissionsUserName = userName || ""
		membersPage.__pendingPermissions = permissions
		membersPage.apiClient.setMemberOrganizationPermissionsByUser(tid, userId, permissions)
		return true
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

	readonly property var __permissionsPopup: orgPermsPopup

	function showMemberOrgPermissionsPopup(memberData) {
		var tid = membersPage.model ? membersPage.model.m_id : ""
		// The ticks of the member shown before must not stay under the new name
		orgPermsPopup.isLoaded = false
		orgPermsPopup.isLoadFailed = false
		orgPermsPopup.isAskedAgain = false
		orgPermsTable.rebuildFromFlatArray([])
		orgPermsPopup.currentMember = memberData
		orgPermsPopup.tenantId = tid || ""
		orgPermsPopup.updateCounts()
		permsLoading.start()
		orgPermsPopup.open()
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
		// A press beside the popup would drop the ticked permissions unseen: it closes by Cancel or Escape only,
		// and with changes it asks first
		closePolicy: Enums.popupCloseOnEscape
		asksBeforeClose: orgPermsPopup.changeCount > 0

		property var currentMember: null
		// The organization the popup was opened in
		property string tenantId: ""
		// The tree shows the permissions of currentMember: before that nothing can be applied
		property bool isLoaded: false
		property bool isLoadFailed: false
		property bool isAskedAgain: false
		// The footer asks whether the changes are dropped. A dialog would open under the popup
		property bool isAskingToClose: false
		// The permissions of the member as loaded
		property var __loadedIds: []
		property int __checkedCount: 0
		// The permissions given and taken since
		property int changeCount: 0

		// Escape again goes back to the changes
		onCloseAttempted: {
			orgPermsPopup.isAskingToClose = !orgPermsPopup.isAskingToClose
		}

		function showLoaded(permissions) {
			orgPermsTable.applySelection(permissions)
			orgPermsPopup.__loadedIds = orgPermsTable.getCheckedIds()
			orgPermsPopup.isLoaded = true
			orgPermsPopup.isLoadFailed = false
			orgPermsPopup.updateCounts()
		}

		function updateCounts() {
			var checkedIds = orgPermsTable.getCheckedIds()
			orgPermsPopup.__checkedCount = checkedIds.length
			orgPermsPopup.isAskingToClose = false
			if (!orgPermsPopup.isLoaded) {
				orgPermsPopup.changeCount = 0
				return
			}
			var loaded = {}
			for (var i = 0; i < orgPermsPopup.__loadedIds.length; i++)
				loaded[orgPermsPopup.__loadedIds[i]] = true
			var keptCount = 0
			for (var k = 0; k < checkedIds.length; k++) {
				if (loaded[checkedIds[k]] === true)
					keptCount++
			}
			orgPermsPopup.changeCount = (checkedIds.length - keptCount) + (orgPermsPopup.__loadedIds.length - keptCount)
		}

		function requestClose() {
			if (orgPermsPopup.changeCount > 0)
				orgPermsPopup.isAskingToClose = true
			else
				orgPermsPopup.close()
		}

		function apply() {
			if (!orgPermsPopup.isLoaded || !orgPermsPopup.currentMember)
				return
			// While the change of another member is being saved the ticks stay
			if (membersPage.applyMemberPermissions(orgPermsPopup.currentMember.id, orgPermsTable.getCheckedIds(),
					orgPermsPopup.currentMember.name || "", orgPermsPopup.tenantId))
				orgPermsPopup.close()
		}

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
				objectName: "MemberPermissionsTable"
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
					orgPermsPopup.updateCounts()
				}
			}

			BaseText {
				objectName: "MemberPermissionsLoadFailed"
				anchors.centerIn: orgPermsTable
				width: orgPermsTable.width - 2 * Style.marginXL
				visible: orgPermsPopup.isLoadFailed
				horizontalAlignment: Text.AlignHCenter
				wrapMode: Text.WordWrap
				text: qsTr("The permissions of the member could not be loaded. Close the window and open it again.")
				font.pixelSize: Style.fontSizeM
				color: Style.errorTextColor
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
					visible: orgPermsPopup.isLoaded && !orgPermsPopup.isAskingToClose
					text: (orgPermsPopup.__checkedCount > 0
						? qsTr("%1 permission(s) selected").arg(orgPermsPopup.__checkedCount)
						: qsTr("No permissions selected"))
						+ (orgPermsPopup.changeCount > 0 ? " · " + qsTr("changes: %1").arg(orgPermsPopup.changeCount) : "")
					font.pixelSize: Style.fontSizeS
					color: Style.inactiveTextColor
				}

				BaseText {
					objectName: "MemberPermissionsQuestion"
					anchors.left: parent.left
					anchors.leftMargin: Style.marginM
					anchors.right: questionButtons.left
					anchors.rightMargin: Style.marginM
					anchors.verticalCenter: parent.verticalCenter
					visible: orgPermsPopup.isAskingToClose
					wrapMode: Text.WordWrap
					text: qsTr("The changes are not saved. Close the window and lose them?")
					font.pixelSize: Style.fontSizeM
					color: Style.textColor
				}

				Row {
					id: questionButtons

					anchors.right: parent.right
					anchors.rightMargin: Style.marginM
					anchors.verticalCenter: parent.verticalCenter
					spacing: Style.marginL
					visible: orgPermsPopup.isAskingToClose

					Button {
						objectName: "MemberPermissionsKeep"
						anchors.verticalCenter: parent.verticalCenter
						text: qsTr("Keep editing")
						onClicked: {
							orgPermsPopup.isAskingToClose = false
						}
					}

					Button {
						objectName: "MemberPermissionsDiscard"
						anchors.verticalCenter: parent.verticalCenter
						text: qsTr("Discard changes")
						variant: "danger"
						onClicked: {
							orgPermsPopup.close()
						}
					}
				}

				Row {
					anchors.right: parent.right
					anchors.rightMargin: Style.marginM
					anchors.verticalCenter: parent.verticalCenter
					spacing: Style.marginL
					visible: !orgPermsPopup.isAskingToClose

					Button {
						id: cancelBtn
						anchors.verticalCenter: parent.verticalCenter
						text: qsTr("Cancel")
						onClicked: {
							orgPermsPopup.requestClose()
						}
					}

					Button {
						id: applyBtnRect
						anchors.verticalCenter: parent.verticalCenter
						text: qsTr("Apply")
						variant: "primary"
						objectName: "MemberPermissionsApply"
						enabled: orgPermsPopup.isLoaded
						onClicked: {
							orgPermsPopup.apply()
						}
					}
				}
			}
		}
	}

	Connections {
		target: membersPage.apiClient
		function onOrganizationPermissionsReceived() {
			// Once shown, the tree keeps the ticks of the user: a later answer asked by another page does not replace them
			if (orgPermsPopup.opened && orgPermsPopup.currentMember && !orgPermsPopup.isLoaded) {
				var client = membersPage.apiClient
				if (client.memberOrganizationPermissionsUserId === orgPermsPopup.currentMember.id
						&& client.memberOrganizationPermissionsTenantId === orgPermsPopup.tenantId) {
					orgPermsTable.rebuildFromFlatArray(client.organizationPermissions)
					orgPermsPopup.showLoaded(membersPage.__toList(client.memberOrganizationPermissions))
					permsLoading.stop()
				}
				else if (!orgPermsPopup.isAskedAgain) {
					// The answer is of another request, sent after the one of the popup and in its place: asked again, once
					orgPermsPopup.isAskedAgain = true
					client.fetchOrganizationPermissions(orgPermsPopup.tenantId, orgPermsPopup.currentMember.id)
				}
				else {
					orgPermsPopup.isLoadFailed = true
					permsLoading.stop()
				}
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
			orgPermsPopup.isLoadFailed = orgPermsPopup.opened && !orgPermsPopup.isLoaded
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
	// The members selected that can be excluded: the owner, the creator and the current user are not excluded by
	// others, and an external user is no member
	function __excludableSelectedIds() {
		var tenant = membersPage.model
		var ids = []
		var selectedIds = membersPage.selectionManager ? membersPage.selectionManager.selectedIds : []
		for (var k = 0; k < selectedIds.length; k++) {
			var selectedId = selectedIds[k]
			if (tenant && (selectedId === tenant.m_ownerId || selectedId === tenant.m_creatorId || selectedId === tenant.m_currentUserId))
				continue
			if (membersPage.__isExternalUser(selectedId))
				continue
			ids.push(selectedId)
		}
		return ids
	}

	function excludeSelected() {
		if (!membersPage.__canExcludeMember)
			return
		var ids = membersPage.__excludableSelectedIds()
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
					},
					false,
					true
					)
	}

	function editSelected() {
		if (!membersPage.__canEditMember || !membersPage.selectionManager || membersPage.selectionManager.selectedIds.length !== 1)
			return
		var selId = membersPage.selectionManager.selectedIds[0]
		var item = membersPage.__findItemById(selId)
		if (item)
			membersPage.openEdit(selId, item.title, "")
	}

	// The users of the system that are not members yet, chosen in a popup under the button
	function openInvitation(button) {
		if (!membersPage.__canInviteMember)
			return
		// The server offers no members; who is invited already is checked when the invitations go
		var point = button.mapToItem(null, 0, button.height)
		ModalDialogManager.openDialog(membersSelectPopupComp, {
										  "x": point.x,
										  "y": point.y
									  })
	}

	// One member, not an invitation, is edited
	readonly property bool __oneMemberSelected: membersPage.__selectedCount === 1
		&& membersPage.selectionManager.selectedIds[0].indexOf("inv_") !== 0

	Component {
		id: memberHeaderButtonsComp

		Flow {
			id: headerButtonsRow
			width: Math.min(membersPage.commandsLineWidth(headerButtonsRow), membersPage.contentWidth)
			spacing: Style.marginS
			visible: membersPage.__canCreateMember
				|| membersPage.__canInviteMember
				|| membersPage.__canEditMember
				|| membersPage.__canExcludeMember

			Button {
				objectName: "MembersExcludeButton"
				text: qsTr("Exclude…")
				visible: membersPage.__canExcludeMember
				enabled: membersPage.__selectedCount > 0
				onClicked: membersPage.excludeSelected()
			}

			Button {
				objectName: "MembersEditButton"
				text: qsTr("Edit")
				visible: membersPage.__canEditMember
				enabled: membersPage.__oneMemberSelected
				onClicked: membersPage.editSelected()
			}

			Button {
				objectName: "MembersCreateUserButton"
				text: qsTr("Create User")
				visible: membersPage.__canCreateMember
				onClicked: membersPage.createUser(false)
			}

			Button {
				objectName: "MembersCreateExternalUserButton"
				text: qsTr("Create External User")
				visible: membersPage.__canCreateMember
				onClicked: membersPage.createUser(true)
			}

			Button {
				id: inviteMemberBtn
				objectName: "MembersInviteButton"
				variant: "primary"
				text: qsTr("Create Invitation")
				visible: membersPage.__canInviteMember
				onClicked: membersPage.openInvitation(inviteMemberBtn)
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
