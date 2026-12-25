import QtQuick 2.12
import QtTest 1.12
import Acf 1.0
import imtcontrols 1.0
import imtcolgui 1.0
import imtauthgui 1.0

TestCase {
	id: testCase

	name: "TenantMembersInvite"
	when: windowShown

	// The application installs the button decorator; the test host has none
	property var previousButtonDecorator: null

	Component {
		id: buttonDecoratorComp

		ButtonDecorator {
		}
	}

	function initTestCase(){
		previousButtonDecorator = Style.buttonDecorator
		Style.buttonDecorator = buttonDecoratorComp
	}

	// A failed test must not leave its popup to the next one
	function cleanup(){
		while (ModalDialogManager.count > 0){
			ModalDialogManager.closeDialog()
		}
	}

	function cleanupTestCase(){
		Style.buttonDecorator = previousButtonDecorator
	}

	Component {
		id: stateManagerComp

		QtObject {
			property bool canInviteOrganizationMember: true
			property bool canExcludeOrganizationMember: false
			property bool canChangeOrganizationMember: false
			property bool canChangeOrganizationMemberRole: false
			property bool canManageOrganizationMembers: true

			function hasAnyPermission(ids){ return true }
			function hasPermission(id){ return true }
			function isOwner(userId){ return false }
			function isInvitationExpired(invitation){ return false }
			function formatInvitationInfo(invitedByName, expiresAt){ return "" }
		}
	}

	Component {
		id: apiClientComp

		QtObject {
			// The people of the organization as the server gives them: "member" is a member, "invitee" is invited
			property var people: [{"kind": "Invitation", "userId": "invitee", "userName": "Invitee", "invitationId": "i1"},
				{"kind": "Member", "userId": "member", "userName": "Member", "organizationPermissions": []}]
			property var memberRequests: []
			property var invited: []

			signal invitationCreated()

			function fetchOrganizationMemberPage(tenantId, request, callback){
				memberRequests.push(request)
				let rows = []
				for (let i = 0; i < people.length; ++i){
					if (request.userIds.length === 0 || request.userIds.indexOf(people[i].userId) >= 0){
						rows.push(people[i])
					}
				}
				callback({"rows": rows.slice(request.offset, request.offset + request.count), "totalCount": rows.length}, "")
			}

			function createInvitation(tenantId, userId){
				invited.push({"tenantId": tenantId, "userId": userId})
			}

			function fetchOrganizationPermissions(tenantId, userId){}

			property FilterableSelectDataProvider invitableUsersListDataProvider: FilterableSelectDataProvider {
				multiSelect: true

				function executeRequest(requestId, count, offset, filter){
					let users = [{"id": "u1", "title": "User 1"}, {"id": "u2", "title": "User 2"}, {"id": "u3", "title": "User 3"}, {"id": "u4", "title": "User 4"}, {"id": "u5", "title": "User 5"}]
					let found = []
					for (let i = 0; i < users.length; ++i){
						if (users[i].title.indexOf(filter) >= 0){
							found.push(users[i])
						}
					}
					onRequestSuccess(requestId, found)
				}

				function executeFetchByIds(requestId, ids){
					onFetchByIdsSuccess(requestId, [])
				}
			}
		}
	}

	// As the server: answers when the test says so, in pages, without the selected users
	Component {
		id: serverApiClientComp

		QtObject {
			// The people of the organization as the server gives them: "member" is a member, "invitee" is invited
			property var people: [{"kind": "Invitation", "userId": "invitee", "userName": "Invitee", "invitationId": "i1"},
				{"kind": "Member", "userId": "member", "userName": "Member", "organizationPermissions": []}]
			property var memberRequests: []
			property var invited: []

			signal invitationCreated()

			function fetchOrganizationMemberPage(tenantId, request, callback){
				memberRequests.push(request)
				let rows = []
				for (let i = 0; i < people.length; ++i){
					if (request.userIds.length === 0 || request.userIds.indexOf(people[i].userId) >= 0){
						rows.push(people[i])
					}
				}
				callback({"rows": rows.slice(request.offset, request.offset + request.count), "totalCount": rows.length}, "")
			}

			function createInvitation(tenantId, userId){
				invited.push({"tenantId": tenantId, "userId": userId})
			}

			function fetchOrganizationPermissions(tenantId, userId){}

			property FilterableSelectDataProvider invitableUsersListDataProvider: FilterableSelectDataProvider {
				multiSelect: true
				pageSize: 20

				property var requests: []

				function executeRequest(requestId, count, offset, filter){
					requests.push({"requestId": requestId, "count": count, "offset": offset})
				}

				function executeFetchByIds(requestId, ids){
					onFetchByIdsSuccess(requestId, [])
				}

				function answer(){
					let request = requests.shift()
					let selectedIds = getSelectedIds()
					let found = []
					for (let i = 0; i < 60; ++i){
						if (selectedIds.indexOf("u" + i) < 0){
							found.push({"id": "u" + i, "title": "User " + i})
						}
					}
					onRequestSuccess(request.requestId, found.slice(request.offset, request.offset + request.count))
				}

				function fail(){
					onRequestError(requests.shift().requestId, "Server is down")
				}
			}
		}
	}

	Component {
		id: dialogViewComp

		DialogManagerView {
			width: 800
			height: 600
		}
	}

	Component {
		id: pageComp

		TenantMembersPage {
			width: 800
			height: 600
		}
	}

	function findItem(item, check){
		if (check(item)){
			return item
		}

		for (let i = 0; i < item.children.length; ++i){
			let found = findItem(item.children[i], check)
			if (found){
				return found
			}
		}

		return null
	}

	function openInvitePopup(windowHeight, apiClient){
		// Above the page made after it, as the dialogs of the application are: the page (its list while it loads) would take the pointer
		let dialogView = createTemporaryObject(dialogViewComp, testCase.parent, windowHeight ? {"height": windowHeight, "z": 10} : {"z": 10})
		let stateManager = createTemporaryObject(stateManagerComp, testCase)
		let client = apiClient ? apiClient : createTemporaryObject(apiClientComp, testCase)
		let page = createTemporaryObject(pageComp, testCase.parent, {"stateManager": stateManager, "apiClient": client,
			"model": {"m_id": "tenant", "m_ownerId": "", "m_creatorId": "", "m_currentUserId": ""}})
		wait(100)

		let inviteLink = findItem(page, function(item){ return item.objectName === "MembersInviteButton" && item.visible })
		verify(inviteLink, "The invitation button is shown")
		mouseClick(inviteLink)

		let popup = null
		tryVerify(function(){
			popup = findItem(dialogView, function(item){ return item.newSelection !== undefined && item.closePopup !== undefined })
			return popup !== null
		}, 3000, "The invite popup opens")
		wait(100)

		return {"dialogView": dialogView, "stateManager": stateManager, "apiClient": client, "page": page, "popup": popup}
	}

	function inviteButton(popup){
		return findItem(popup, function(item){ return item.text !== undefined && String(item.text).indexOf("Invite (") === 0 })
	}

	// Ticking users sends nothing; the Invite button sends the ticked ones once
	function test_inviteButtonSendsTheTickedUsers(){
		let context = openInvitePopup()
		let readCount = context.apiClient.memberRequests.length

		context.popup.selectionChanged(["u1"])
		context.popup.selectionChanged(["u1", "u2"])

		compare(context.apiClient.invited.length, 0, "A tick does not invite")
		let button = inviteButton(context.popup)
		verify(button)
		compare(button.text, "Invite (2)")

		mouseClick(button)

		compare(context.apiClient.invited.length, 2)
		compare(context.apiClient.invited[0].tenantId, "tenant")
		compare(context.apiClient.invited[0].userId, "u1")
		compare(context.apiClient.invited[1].userId, "u2")
		tryCompare(ModalDialogManager, "count", 0, 3000, "The popup closes")

		// Only the ticked users were read, not the organization
		compare(context.apiClient.memberRequests.length, readCount + 1)
		compare(context.apiClient.memberRequests[readCount].userIds, ["u1", "u2"])
		compare(context.apiClient.memberRequests[readCount].count, 2)
	}

	// A member or an invited user ticked is not invited again
	function test_membersAndInvitedUsersAreNotInvitedAgain(){
		let context = openInvitePopup()

		context.popup.selectionChanged(["member", "u1", "invitee"])
		mouseClick(inviteButton(context.popup))

		compare(context.apiClient.invited.length, 1)
		compare(context.apiClient.invited[0].userId, "u1")
		tryCompare(ModalDialogManager, "count", 0, 3000)
	}

	// The popup is opened without the list of the members: the server offers no members
	function test_thePopupGetsNoMemberList(){
		let context = openInvitePopup()

		compare(context.popup.preselectedIds.length, 0)
		context.popup.closePopup()
		tryCompare(ModalDialogManager, "count", 0, 3000)
	}

	function test_closedPopupInvitesNobody(){
		let context = openInvitePopup()

		context.popup.selectionChanged(["u1"])
		context.popup.closePopup()

		tryCompare(ModalDialogManager, "count", 0, 3000)
		compare(context.apiClient.invited.length, 0)
	}

	function test_inviteButtonWaitsForASelection(){
		let context = openInvitePopup()

		let button = inviteButton(context.popup)
		verify(button)
		compare(button.text, "Invite (0)")
		verify(!button.enabled)

		context.popup.closePopup()
		tryCompare(ModalDialogManager, "count", 0, 3000)
	}

	// On a short window the list gives way: the Invite button, the only way to send, stays inside the popup
	function test_inviteButtonStaysReachableOnAShortWindow(){
		let context = openInvitePopup(360)
		// Ticked rows fill the group of the selected users above the list
		for (let i = 0; i < 4; ++i){
			context.popup.handleItemClick(context.popup.getItemId(i), i)
		}
		wait(100)
		compare(context.popup.newSelection.length, 4)

		let button = inviteButton(context.popup)
		verify(button)
		let bottomInPopup = button.mapToItem(context.popup, 0, button.height).y
		let bottomInWindow = button.mapToItem(context.dialogView, 0, button.height).y
		verify(bottomInPopup <= context.popup.height, "In the popup: " + bottomInPopup + " of " + context.popup.height)
		verify(bottomInWindow <= context.dialogView.height, "In the window: " + bottomInWindow + " of " + context.dialogView.height)

		mouseClick(button)
		compare(context.apiClient.invited.length, 4)
	}

	// Keyboard only: the Tab cycle reaches the Invite button after the list, and Return presses it
	function test_keyboardReachesTheInviteButton(){
		let context = openInvitePopup()
		context.popup.handleItemClick(context.popup.getItemId(0), 0)
		wait(100)
		let button = inviteButton(context.popup)
		verify(button.enabled)

		// filter → "Clear all" → selected users → list → Invite
		for (let i = 0; i < 4; ++i){
			keyClick(Qt.Key_Tab)
			wait(50)
		}
		verify(button.activeFocus, "Tab reaches the Invite button")

		keyClick(Qt.Key_Return)
		compare(context.apiClient.invited.length, 1)
	}

	// Tab to the Invite button with one user ticked
	function tabToTheInviteButton(context){
		context.popup.handleItemClick(context.popup.getItemId(0), 0)
		wait(100)
		for (let i = 0; i < 4; ++i){
			keyClick(Qt.Key_Tab)
			wait(50)
		}
		verify(inviteButton(context.popup).activeFocus, "Tab reaches the Invite button")
	}

	// The pointer comes from outside the list onto the second row
	function hoverTheSecondRow(context){
		let list = findItem(context.popup, function(item){ return item.itemCount !== undefined && item.contentY !== undefined })
		verify(list)
		mouseMove(list, 20, -10)
		wait(50)
		mouseMove(list, 20, context.popup.itemHeight * 1.5)
		wait(50)
		mouseMove(list, 22, context.popup.itemHeight * 1.5)
		wait(100)
	}

	// Mouse after keyboard: the hovered row takes over, Return toggles it instead of sending
	function test_hoverAfterTheButtonTogglesTheRow(){
		let context = openInvitePopup()
		tabToTheInviteButton(context)

		hoverTheSecondRow(context)
		keyClick(Qt.Key_Return)
		wait(100)

		compare(context.apiClient.invited.length, 0, "Return toggles the hovered row")
		compare(context.popup.newSelection.length, 2)
	}

	// A click into the filter takes the focus: the next Tab starts the cycle again
	function test_filterClickAfterTheButtonRestartsTheCycle(){
		let context = openInvitePopup()
		tabToTheInviteButton(context)

		let filter = findItem(context.popup, function(item){ return item.placeHolderText !== undefined && item.textInputFocus !== undefined })
		verify(filter)
		mouseClick(filter)
		wait(100)
		keyClick(Qt.Key_Tab)
		wait(50)

		verify(!inviteButton(context.popup).activeFocus)
		verify(context.popup.__internal.clearAllFocused, "Tab from the filter goes to \"Clear all\"")
	}

	function test_hoverAfterTheSelectedGroupTogglesTheRow_data(){
		return [
			{"tag": "\"Clear all\"", "tabs": 1},
			{"tag": "selected user", "tabs": 2}
		]
	}

	// A hovered row takes over from "Clear all" and the selected users too: Return toggles it, the selection stays
	function test_hoverAfterTheSelectedGroupTogglesTheRow(data){
		let context = openInvitePopup()
		context.popup.handleItemClick(context.popup.getItemId(0), 0)
		wait(100)
		for (let i = 0; i < data.tabs; ++i){
			keyClick(Qt.Key_Tab)
			wait(50)
		}

		hoverTheSecondRow(context)
		keyClick(Qt.Key_Return)
		wait(100)

		compare(context.popup.newSelection.length, 2, "Return toggles the hovered row")
	}

	// The pointer rests on the list: rows that move under it after a keyboard removal do not take the keyboard target
	function test_keyboardRemovalUnderAStillPointerKeepsTheTarget(){
		let context = openInvitePopup()
		context.popup.handleItemClick(context.popup.getItemId(0), 0)
		context.popup.handleItemClick(context.popup.getItemId(1), 1)
		context.popup.handleItemClick(context.popup.getItemId(2), 2)
		wait(100)
		hoverTheSecondRow(context)
		compare(context.popup.focusedIndex, 1)

		// list → the last selected user
		keyClick(Qt.Key_Tab, Qt.ShiftModifier)
		wait(50)
		compare(context.popup.__internal.selectedFocusedIndex, 2)
		keyClick(Qt.Key_Return)
		wait(100)
		compare(context.popup.newSelection.length, 2)
		compare(context.popup.__internal.selectedFocusedIndex, 1, "The target stays in the selected group")
		compare(context.popup.focusedIndex, -1)

		keyClick(Qt.Key_Return)
		wait(100)
		compare(context.popup.newSelection.length, 1, "Return removes the next selected user")
	}

	function test_backFromTheButtonGoesToTheLastRow_data(){
		return [
			{"tag": "Shift+Tab", "key": Qt.Key_Tab, "modifiers": Qt.ShiftModifier},
			{"tag": "Up", "key": Qt.Key_Up, "modifiers": Qt.NoModifier}
		]
	}

	// Back from the button goes to the last row, which Return toggles
	function test_backFromTheButtonGoesToTheLastRow(data){
		let context = openInvitePopup()
		tabToTheInviteButton(context)

		keyClick(data.key, data.modifiers)
		wait(50)

		verify(!inviteButton(context.popup).activeFocus)
		compare(context.popup.focusedIndex, 4)
		keyClick(Qt.Key_Return)
		wait(100)
		compare(context.apiClient.invited.length, 0)
		compare(context.popup.newSelection.length, 2)
	}

	// The filter matches nobody: back from the button goes to the last selected user, which Return removes
	function test_backFromTheButtonOverAnEmptyListGoesToTheSelectedUser_data(){
		return test_backFromTheButtonGoesToTheLastRow_data()
	}

	function test_backFromTheButtonOverAnEmptyListGoesToTheSelectedUser(data){
		let context = openInvitePopup()
		context.popup.handleItemClick(context.popup.getItemId(0), 0)
		wait(100)
		keyClick("z")
		tryVerify(function(){ return context.popup.dataProvider.items.length === 0 }, 3000, "The filter matches nobody")
		wait(100)
		// filter → "Clear all" → selected user → Invite: the empty list is no stop
		for (let i = 0; i < 3; ++i){
			keyClick(Qt.Key_Tab)
			wait(50)
		}
		verify(inviteButton(context.popup).activeFocus, "Tab reaches the Invite button")

		keyClick(data.key, data.modifiers)
		wait(50)

		compare(context.popup.__internal.selectedFocusedIndex, 0)
		keyClick(Qt.Key_Return)
		wait(100)
		compare(context.popup.newSelection.length, 0, "Return removes the selected user")
		compare(context.apiClient.invited.length, 0)
	}

	// Ticked users go to the group above the list, which gives way: the popup keeps its height
	function test_tickingKeepsThePopupHeight(){
		let context = openInvitePopup()
		let height = context.popup.height

		for (let i = 0; i < 5; ++i){
			context.popup.handleItemClick(context.popup.getItemId(i), i)
			wait(50)
			compare(context.popup.height, height, (i + 1) + " ticked")
		}

		let list = findItem(context.popup, function(item){ return item.itemCount !== undefined && item.contentY !== undefined })
		verify(list.height >= 3 * context.popup.itemHeight, "The list keeps three rows: " + list.height)
	}

	function openServerPopup(){
		let apiClient = createTemporaryObject(serverApiClientComp, testCase)
		let provider = apiClient.invitableUsersListDataProvider
		let context = openInvitePopup(0, apiClient)
		compare(provider.requests.length, 1, "The first page is asked")
		provider.answer()
		wait(50)
		context.provider = provider
		context.list = findItem(context.popup, function(item){ return item.itemCount !== undefined && item.contentY !== undefined })
		context.statusBar = findItem(context.popup, function(item){ return item.objectName === "FilterableSelectPageStatus" })
		// Not the caption of the busy ring
		context.statusText = findItem(context.statusBar, function(item){ return item.text !== undefined && item.elide !== undefined && item.text !== "Loading..." })
		return context
	}

	function loadingOverlayShown(popup){
		return findItem(popup, function(item){ return item.objectName === "BusyIndicator" && item.indicatorSize === 30 && item.visible }) !== null
	}

	// Until the answer to a tick arrives, the list stays as it was: no blank list and no loading overlay
	function test_tickKeepsTheRowsUntilTheAnswer(){
		let context = openServerPopup()
		compare(context.provider.items.length, 20)

		context.popup.handleItemClick("u2", 2)
		wait(50)
		compare(context.provider.requests.length, 1, "The rows are read again")
		compare(context.provider.items.length, 20, "The rows are kept meanwhile")
		compare(context.list.itemCount, 20)
		verify(!loadingOverlayShown(context.popup), "No loading overlay over the list")
		verify(!context.statusBar.visible, "No loading bar either")

		context.provider.answer()
		wait(50)
		compare(context.provider.items.length, 20)
		compare(context.provider.items[2].id, "u3", "The ticked user left the list")
	}

	// A tick deep in the list reads all loaded rows at once, so the reader stays where they were
	function test_tickReadsAllLoadedRows(){
		let context = openServerPopup()
		context.list.contentY = context.list.contentHeight - context.list.height
		wait(50)
		compare(context.provider.requests.length, 1, "The end of the list asks for the next page")
		context.provider.answer()
		wait(100)
		compare(context.provider.items.length, 40)

		context.list.contentY = 15 * context.popup.itemHeight
		wait(50)
		context.popup.handleItemClick("u16", 16)
		wait(50)
		compare(context.provider.requests.length, 1)
		compare(context.provider.requests[0].count, 40, "All loaded rows are asked")
		compare(context.provider.requests[0].offset, 0)

		context.provider.fetchMore()
		compare(context.provider.requests.length, 1, "No page is asked while the rows are read again")

		context.provider.answer()
		wait(100)
		compare(context.provider.items.length, 40)
		verify(context.provider.hasMore, "A full answer leaves more to load")
		compare(context.list.contentY, 15 * context.popup.itemHeight, "The reader stays where they were")
	}

	// The next page is shown as a bar over the list; a failure there offers a retry and keeps the rows
	function test_pageStatusBar(){
		let context = openServerPopup()
		verify(!context.statusBar.visible)

		context.provider.fetchMore()
		wait(50)
		verify(context.statusBar.visible, "Loading the next page shows the bar")
		compare(context.statusText.text, "Loading more...")

		context.provider.fail()
		wait(50)
		verify(context.statusBar.visible, "A failure keeps the bar")
		compare(context.statusText.text, "Loading failed. Click to retry")
		compare(context.list.itemCount, 20, "The rows stay")

		mouseClick(context.statusBar)
		wait(50)
		compare(context.provider.requests.length, 1, "A click retries")
		compare(context.provider.requests[0].offset, 20, "The page that failed")
		context.provider.answer()
		wait(50)
		verify(!context.statusBar.visible)
		compare(context.provider.items.length, 40)
	}

	// A failed read after a tick is retried as that read, not as the next page
	function test_failedReloadIsRetriedAsAReload(){
		let context = openServerPopup()
		context.popup.handleItemClick("u0", 0)
		wait(50)
		context.provider.fail()
		wait(50)
		compare(context.provider.items.length, 20, "The rows stay")

		context.provider.retry()
		compare(context.provider.requests.length, 1)
		compare(context.provider.requests[0].offset, 0)
		compare(context.provider.requests[0].count, 20)
	}
}