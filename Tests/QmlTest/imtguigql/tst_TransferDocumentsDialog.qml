// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import QtTest 1.12
import Acf 1.0
import imtcontrols 1.0
import imtguigql 1.0
import imtauthgui 1.0
import imtqmltest 1.0

TestCase {
	id: testCase
	name: "TransferDocumentsDialog"
	when: windowShown

	Component {
		id: dialogViewComp
		DialogManagerView {
			width: 1000
			height: 800
		}
	}

	Component {
		id: dialogComp
		TransferDocumentsDialog {
		}
	}

	function init() {
		GqlTestTransport.reset()
	}

	function cleanup() {
		while (ModalDialogManager.count > 0)
			ModalDialogManager.closeDialog()
	}

	function findItem(item, check) {
		if (check(item))
			return item
		for (let i = 0; i < item.children.length; ++i) {
			let found = findItem(item.children[i], check)
			if (found)
				return found
		}
		return null
	}

	function organizations(prefix, count) {
		let result = []
		for (let i = 0; i < count; i++)
			result.push({"id": prefix + i, "name": prefix + " " + i, "role": "Member", "isActive": true, "isDelegated": false})
		return result
	}

	function answer(list) {
		return JSON.stringify({"data": {"GetUserOrganizations": {"organizations": list}}})
	}

	// The requests for the organizations, parsed as the server parses them
	function reads() {
		let result = []
		let requests = GqlTestTransport.requests()
		for (let i = 0; i < requests.length; i++) {
			let request = GqlTestTransport.parseRequest(requests[i].body)
			verify(request.parsed, "server-side parser rejected: " + requests[i].body)
			if (request.commandId === "GetUserOrganizations")
				result.push(request.params.input)
		}
		return result
	}

	function openDialog(dialogView) {
		ModalDialogManager.openDialog(dialogComp, {"collectionId": "Devices", "objectIds": ["d1"], "objectNames": ["Pump"]})
		let dialog = null
		tryVerify(function() {
			dialog = findItem(dialogView, function(item) { return item.filteredTargets !== undefined })
			return dialog !== null
		}, 3000, "The dialog opens")
		return dialog
	}

	function test_filterOrganizationsLocally() {
		GqlTestTransport.queueResponse("GetUserOrganizations", answer(organizations("Acme", 60)))
		const dialogView = createTemporaryObject(dialogViewComp, testCase.parent)
		const dialog = openDialog(dialogView)
		tryVerify(function() { return dialog.contentItem !== null }, 3000)
		tryVerify(function() { return !dialog.isLoading }, 3000)
		compare(reads().length, 1)
		const count = dialog.targets.length
		verify(count >= 60)

		dialog.filterTargets("  ACME 59 ")
		compare(dialog.filteredTargets.length, 1)
		compare(dialog.filteredTargets[0].id, "Acme59")
		dialog.filterTargets("Missing")
		compare(dialog.filteredTargets.length, 0)
		dialog.filterTargets("")
		compare(dialog.filteredTargets.length, count)
		compare(reads().length, 1)
	}

	function targetIds(targets) {
		return targets.map(function(target) { return target.id })
	}

	// A system document is in no space of the user, so it may come to the current one as well
	function test_systemDocumentsGetTheCurrentSpaceAsTarget() {
		const previousTenantId = AuthorizationController.currentTenantId
		const previousUserId = AuthorizationController.userTokenProvider.userId
		GqlTestTransport.queueResponse("GetUserOrganizations", answer(organizations("Acme", 2)))
		const dialogView = createTemporaryObject(dialogViewComp, testCase.parent)
		const dialog = openDialog(dialogView)
		tryVerify(function() { return !dialog.isLoading }, 3000)
		const data = {"organizations": organizations("Acme", 2)}
		AuthorizationController.userTokenProvider.userId = "user-1"

		AuthorizationController.currentTenantId = "Acme0"
		const ordinaryIds = targetIds(dialog.readTargets(data))
		dialog.hasSystemDocuments = true
		const systemIds = targetIds(dialog.readTargets(data))

		AuthorizationController.currentTenantId = ""
		const personalSystemIds = targetIds(dialog.readTargets(data))
		dialog.hasSystemDocuments = false
		const personalOrdinaryIds = targetIds(dialog.readTargets(data))

		AuthorizationController.currentTenantId = previousTenantId
		AuthorizationController.userTokenProvider.userId = previousUserId

		verify(ordinaryIds.indexOf("Acme0") < 0)
		verify(ordinaryIds.indexOf("Acme1") >= 0)
		verify(systemIds.indexOf("Acme0") >= 0)
		verify(systemIds.indexOf("user-1") >= 0)
		verify(personalSystemIds.indexOf("user-1") >= 0)
		verify(personalOrdinaryIds.indexOf("user-1") < 0)
	}

	// Only the superuser makes documents system ones; the server refuses everyone else as well
	function test_superuserGetsTheSystemTarget() {
		const previousIsSuperuser = AuthorizationController.userTokenProvider.isSuperuser
		GqlTestTransport.queueResponse("GetUserOrganizations", answer(organizations("Acme", 1)))
		const dialogView = createTemporaryObject(dialogViewComp, testCase.parent)
		const dialog = openDialog(dialogView)
		tryVerify(function() { return !dialog.isLoading }, 3000)

		AuthorizationController.userTokenProvider.isSuperuser = true
		let targets = dialog.readTargets({"organizations": organizations("Acme", 1)})
		compare(targets[0].id, "System")
		compare(targets[0].tenantType, "System")

		AuthorizationController.userTokenProvider.isSuperuser = false
		targets = dialog.readTargets({"organizations": organizations("Acme", 1)})
		for (let i = 0; i < targets.length; i++)
			verify(targets[i].tenantType !== "System")

		AuthorizationController.userTokenProvider.isSuperuser = previousIsSuperuser
	}
}
