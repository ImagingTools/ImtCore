// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import QtTest 1.12
import Acf 1.0
import imtcontrols 1.0
import imtguigql 1.0
import imtqmltest 1.0

// The spaces a user may move documents to: very many organizations are searched on the server and read a portion at a time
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

	function answer(list, totalCount) {
		return JSON.stringify({"data": {"GetUserOrganizations": {"organizations": list, "totalCount": totalCount}}})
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
			dialog = findItem(dialogView, function(item) { return item.organizationsPageSize !== undefined })
			return dialog !== null
		}, 3000, "The dialog opens")
		return dialog
	}

	function test_theOrganizationsAreSearchedAndReadAPortionAtATime() {
		GqlTestTransport.queueResponse("GetUserOrganizations", answer(organizations("a", 50), 120))
		const dialogView = createTemporaryObject(dialogViewComp, testCase.parent)
		const dialog = openDialog(dialogView)

		// Without a style for dialogs the body is still made
		tryVerify(function() { return dialog.contentItem !== null }, 3000, "The body of the dialog is made")

		tryVerify(function() { return !dialog.isLoading }, 3000)
		compare(reads().length, 1)
		compare(reads()[0].offset, 0)
		compare(reads()[0].count, 50)
		compare(reads()[0].text || "", "")
		verify(dialog.hasMoreOrganizations)

		// The next portion starts after the organizations read, the skipped ones included
		GqlTestTransport.queueResponse("GetUserOrganizations", answer(organizations("b", 50), 120))
		dialog.loadMoreTargets()
		dialog.loadMoreTargets()
		tryVerify(function() { return !dialog.isLoadingMore }, 3000)
		compare(reads().length, 2, "One portion at a time")
		compare(reads()[1].offset, 50)
		compare(dialog.organizationsRead, 100)

		// The text is searched on the server, from the start
		GqlTestTransport.queueResponse("GetUserOrganizations", answer(organizations("c", 2), 2))
		dialog.filterTargets("Acme")
		tryVerify(function() { return !dialog.isLoading }, 3000)
		compare(reads()[2].text, "Acme")
		compare(reads()[2].offset, 0)
		verify(!dialog.hasMoreOrganizations)
		let names = []
		for (let i = 0; i < dialog.targets.length; i++)
			names.push(dialog.targets[i].id)
		verify(names.indexOf("c0") >= 0 && names.indexOf("c1") >= 0)
		verify(names.indexOf("a0") < 0, "The rows of the earlier text are gone")
	}

	// The answer of a text typed before the last one comes late: it does not replace the last one
	function test_aLateAnswerOfAnEarlierTextIsDropped() {
		GqlTestTransport.queueResponse("GetUserOrganizations", answer([], 0))
		const dialogView = createTemporaryObject(dialogViewComp, testCase.parent)
		const dialog = openDialog(dialogView)
		tryVerify(function() { return !dialog.isLoading }, 3000)

		GqlTestTransport.queueResponse("GetUserOrganizations", answer(organizations("early", 3), 3))
		GqlTestTransport.queueDelay("GetUserOrganizations", 400)
		GqlTestTransport.queueResponse("GetUserOrganizations", answer(organizations("late", 1), 1))
		dialog.filterTargets("A")
		dialog.filterTargets("Ab")
		tryVerify(function() { return !dialog.isLoading }, 3000)
		wait(600)
		let ids = []
		for (let i = 0; i < dialog.targets.length; i++)
			ids.push(dialog.targets[i].id)
		verify(ids.indexOf("late0") >= 0)
		verify(ids.indexOf("early0") < 0)
	}
}
