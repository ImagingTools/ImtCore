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
	columnNames: [qsTr("Name"), qsTr("Access level"), qsTr("Status"), qsTr("Details"), ""]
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
			}, true, true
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
		}, true, true)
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
			true,
			true
		)
	}

	// The member whose permissions are shown in the dialog
	property var __permissionsMember: null

	function showMemberPermissions(memberData) {
		membersPage.__permissionsMember = memberData
		ModalDialogManager.openDialog(memberPermissionsDialogComp, {
			"member": memberData,
			"tenantId": membersPage.model ? (membersPage.model.m_id || "") : ""})
	}

	Component {
		id: memberPermissionsDialogComp

		Dialog {
			id: permissionsDialog
			title: qsTr("Organization Permissions") + " - " + (permissionsDialog.member ? (permissionsDialog.member.name || permissionsDialog.member.id || "") : "")
			width: Math.min(ModalDialogManager.activeView.width - 100, Style.sizeHintXXXL)
			height: Math.max(Style.sizeHintM, Math.min(ModalDialogManager.activeView.height - 100, Style.sizeHintXXXL))
			backgroundColor: Style.baseColor
			// Open until the server has stored the permissions: a refusal does not cost the choice.
			// Cancel and Escape ask first when permissions were given or taken
			notClosingButtons: Enums.apply | Enums.cancel

			// The member and the organization the dialog was opened for: the ticks never go to another one
			property var member: null
			property string tenantId: ""
			property bool isWaiting: false

			Component.onCompleted: {
				addButton(Enums.apply, qsTr("Apply"), false, false, "primary")
				addButton(Enums.cancel, qsTr("Cancel"), true)
			}

			onFinished: {
				var content = permissionsDialog.contentItem
				if (buttonId === Enums.cancel) {
					permissionsDialog.requestClose()
					return
				}
				if (buttonId !== Enums.apply || permissionsDialog.isWaiting || !content || !content.isLoaded || !permissionsDialog.member)
					return
				// While the change of another member is being saved the ticks stay
				if (membersPage.applyMemberPermissions(permissionsDialog.member.id, content.getCheckedIds(),
						permissionsDialog.member.name || "", permissionsDialog.tenantId))
					permissionsDialog.isWaiting = true
			}

			function requestClose() {
				var content = permissionsDialog.contentItem
				if (permissionsDialog.isWaiting)
					return
				if (!content || content.changeCount === 0) {
					permissionsDialog.closeNow()
					return
				}
				ModalDialogManager.showConfirmationDialog(qsTr("Unsaved changes"), qsTr("The changes are not saved. Close the window and lose them?"), function(result) {
					if (result === Enums.yes)
						permissionsDialog.closeNow()
				}, true, true)
			}

			function closeNow() {
				permissionsDialog.notClosingButtons = 0
				permissionsDialog.finished(Enums.close)
			}

			contentComp: Component {
				Item {
					id: permissionsContent
					width: permissionsDialog.width
					height: permissionsDialog.height - 120

					property bool isLoading: true
					// The tree shows the permissions of the member: before that nothing can be applied
					property bool isLoaded: false
					property bool isLoadFailed: false
					property bool isAskedAgain: false
					property var loadedIds: []
					property int checkedCount: 0
					// The permissions given and taken since they were loaded
					property int changeCount: 0

					function getCheckedIds() {
						return permissionsTable.getCheckedIds()
					}

					function updateCounts() {
						var checkedIds = permissionsTable.getCheckedIds()
						permissionsContent.checkedCount = checkedIds.length
						if (!permissionsContent.isLoaded) {
							permissionsContent.changeCount = 0
							return
						}
						var loaded = {}
						for (var i = 0; i < permissionsContent.loadedIds.length; i++)
							loaded[permissionsContent.loadedIds[i]] = true
						var keptCount = 0
						for (var k = 0; k < checkedIds.length; k++) {
							if (loaded[checkedIds[k]] === true)
								keptCount++
						}
						permissionsContent.changeCount = (checkedIds.length - keptCount) + (permissionsContent.loadedIds.length - keptCount)
					}

					function showPermissions() {
						var client = membersPage.apiClient
						permissionsTable.rebuildFromFlatArray(client.organizationPermissions)
						permissionsTable.applySelection(membersPage.__toList(client.memberOrganizationPermissions))
						permissionsContent.loadedIds = permissionsTable.getCheckedIds()
						permissionsContent.isLoading = false
						permissionsContent.isLoadFailed = false
						permissionsContent.isLoaded = true
						permissionsContent.updateCounts()
						permissionsDialog.setButtonEnabled(Enums.apply, true)
					}

					Component.onCompleted: {
						if (membersPage.apiClient && permissionsDialog.member && permissionsDialog.tenantId !== "")
							membersPage.apiClient.fetchOrganizationPermissions(permissionsDialog.tenantId, permissionsDialog.member.id)
					}

					Connections {
						target: membersPage.apiClient

						function onOrganizationPermissionsReceived() {
							// A later answer does not replace the choice of the user
							if (permissionsContent.isLoaded || !permissionsDialog.member)
								return
							var client = membersPage.apiClient
							if (client.memberOrganizationPermissionsUserId === permissionsDialog.member.id
									&& client.memberOrganizationPermissionsTenantId === permissionsDialog.tenantId) {
								permissionsContent.showPermissions()
							}
							else if (!permissionsContent.isAskedAgain) {
								// The answer is of another request, sent after the one of the dialog and in its place: asked again, once
								permissionsContent.isAskedAgain = true
								client.fetchOrganizationPermissions(permissionsDialog.tenantId, permissionsDialog.member.id)
							}
							else {
								permissionsContent.isLoading = false
								permissionsContent.isLoadFailed = true
							}
						}

						function onMemberPermissionsUpdated() {
							if (permissionsDialog.isWaiting) {
								permissionsDialog.isWaiting = false
								permissionsDialog.closeNow()
							}
						}

						// The client tells the reason
						function onRequestFailed(message) {
							if (!permissionsContent.isLoaded) {
								permissionsContent.isLoading = false
								permissionsContent.isLoadFailed = true
							}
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
							permissionsContent.updateCounts()
						}
					}

					BaseText {
						objectName: "MemberPermissionsLoadFailed"
						anchors.centerIn: permissionsTable
						width: permissionsTable.width - 2 * Style.marginXL
						visible: permissionsContent.isLoadFailed
						horizontalAlignment: Text.AlignHCenter
						wrapMode: Text.WordWrap
						text: qsTr("The permissions of the member could not be loaded. Close the window and open it again.")
						font.pixelSize: Style.fontSizeM
						color: Style.errorTextColor
					}

					BaseText {
						id: checkedCountText
						objectName: "MemberPermissionsCount"
						anchors.left: parent.left
						anchors.bottom: parent.bottom
						anchors.leftMargin: Style.marginXL
						visible: permissionsContent.isLoaded
						text: (permissionsContent.checkedCount > 0
							? qsTr("%1 permission(s) selected").arg(permissionsContent.checkedCount)
							: qsTr("No permissions selected"))
							+ (permissionsContent.changeCount > 0 ? " · " + qsTr("changes: %1").arg(permissionsContent.changeCount) : "")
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
			PopupManager.addInfoMessage(membersPage.__getExclusionRefusal(membersPage.selectionManager.selectedIds), true)
			return
		}

		membersPage.confirmExcludeSelected(ids)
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
					membersPage.confirmMakeAdministrator(memberActionMenu.targetUserId, memberActionMenu.targetUserName)
				}
				else if (commandId === "MakeMember") {
					membersPage.confirmMakeMember(memberActionMenu.targetUserId, memberActionMenu.targetUserName)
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
