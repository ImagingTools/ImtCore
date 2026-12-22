// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import QtTest 1.12
import Acf 1.0
import imtcontrols 1.0
import imtauthgui 1.0

TestCase {
	id: testCase
	name: "ContractPartyDialog"
	when: windowShown

	Component {
		id: clientComp
		ContractsApiClient {
			property var reads: []
			function fetchPartyCandidatePage(tenantId, request, callback) {
				reads.push({tenant: tenantId, request: request, respond: callback})
			}
		}
	}

	Component {
		id: dialogViewComp
		DialogManagerView {
			width: 1000
			height: 800
		}
	}

	Component {
		id: dialogComp
		ContractPartyDialog {
		}
	}

	// The body of a dialog is made by its decorator, which the test application has no style for
	property var previousDialogDecorator: null
	property var previousButtonDecorator: null

	Component {
		id: dialogDecoratorComp
		DialogDecorator {
		}
	}

	Component {
		id: buttonDecoratorComp
		ButtonDecorator {
		}
	}

	function initTestCase() {
		previousDialogDecorator = Style.dialogDecorator
		previousButtonDecorator = Style.buttonDecorator
		Style.dialogDecorator = dialogDecoratorComp
		Style.buttonDecorator = buttonDecoratorComp
	}

	function cleanupTestCase() {
		Style.dialogDecorator = previousDialogDecorator
		Style.buttonDecorator = previousButtonDecorator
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

	function okEnabled(dialog) {
		for (let i = 0; i < dialog.buttonsModel.count; i++) {
			if (dialog.buttonsModel.get(i).id === Enums.ok)
				return dialog.buttonsModel.get(i).enabled
		}
		return false
	}

	function okName(dialog) {
		for (let i = 0; i < dialog.buttonsModel.count; i++) {
			if (dialog.buttonsModel.get(i).id === Enums.ok)
				return dialog.buttonsModel.get(i).name
		}
		return ""
	}

	function openDialog(client, dialogView) {
		ModalDialogManager.openDialog(dialogComp, {"contractsApiClient": client, "tenantId": "org", "excludedTenantIds": ["org", "p1"],
			"roles": [{"roleId": "supplier", "name": "Supplier"}], "initialRoleId": "supplier"})
		let dialog = null
		tryVerify(function() {
			dialog = findItem(dialogView, function(item) { return item.excludedTenantIds !== undefined && item.contractsApiClient !== undefined })
			return dialog !== null && dialog.contentItem !== null
		}, 3000, "The dialog opens")
		return dialog
	}

	// The organizations are searched on the server, a portion at a time, without the parties already chosen;
	// the one chosen is the result
	function test_searchesTheCandidatesOnTheServer() {
		const client = createTemporaryObject(clientComp, testCase)
		const dialogView = createTemporaryObject(dialogViewComp, testCase.parent)
		const dialog = openDialog(client, dialogView)
		verify(!okEnabled(dialog), "No organization is chosen yet")
		compare(client.reads.length, 0, "Nothing is read before the choice opens")

		const select = findItem(dialogView, function(item) { return item.objectName === "ContractPartyTenantSelect" })
		verify(select !== null)
		verify(select.visible)
		select.openPopup()
		tryVerify(function() { return client.reads.length > 0 }, 3000, "The choice reads the first portion")

		let read = client.reads[client.reads.length - 1]
		compare(read.tenant, "org")
		compare(read.request.text, "")
		compare(read.request.excludedTenantIds, ["org", "p1"])
		compare(read.request.offset, 0)
		compare(read.request.count, 20)
		read.respond({"candidates": [{"tenantId": "t2", "tenantName": "Beta", "channel": "AddressBook"},
			{"tenantId": "t3", "tenantName": "Gamma", "channel": "CoParty"}], "totalCount": 45}, "")
		compare(select.dataProvider.items.length, 2)
		compare(select.dataProvider.items[1].name, "Gamma")
		compare(select.dataProvider.totalCount, 45)

		// A search is a new first portion of the server
		select.dataProvider.fetch("gam")
		read = client.reads[client.reads.length - 1]
		compare(read.request.text, "gam")
		compare(read.request.offset, 0)
		read.respond({"candidates": [{"tenantId": "t3", "tenantName": "Gamma", "channel": "CoParty"}], "totalCount": 1}, "")
		compare(select.dataProvider.items.length, 1)

		let row = null
		tryVerify(function() {
			row = findItem(dialogView, function(item) { return item.objectName === "FilterableSelectItem_0" })
			return row !== null && row.visible && row.width > 0
		}, 3000, "The rows are shown")
		// The list lays its rows out when it is polished: a click before that hits the old place (Qt 6.11)
		waitForRendering(row)
		mouseClick(row)

		const content = dialog.contentItem
		tryCompare(content, "tenantId", "t3")
		compare(content.tenantName, "Gamma")
		compare(content.roleId, "supplier")
		verify(okEnabled(dialog))
	}

	// A failed read is shown in the choice, not as an empty list
	function test_aFailedReadIsAnError() {
		const client = createTemporaryObject(clientComp, testCase)
		const dialogView = createTemporaryObject(dialogViewComp, testCase.parent)
		openDialog(client, dialogView)
		const select = findItem(dialogView, function(item) { return item.objectName === "ContractPartyTenantSelect" })
		select.openPopup()
		tryVerify(function() { return client.reads.length > 0 }, 3000, "The choice reads the first portion")
		client.reads[client.reads.length - 1].respond(null, "No right")
		verify(select.dataProvider.error !== null)
		compare(select.dataProvider.items.length, 0)
	}

	// A party found by its code offers no organizations and reads none
	function test_byCodeReadsNoCandidates() {
		const client = createTemporaryObject(clientComp, testCase)
		const dialogView = createTemporaryObject(dialogViewComp, testCase.parent)
		ModalDialogManager.openDialog(dialogComp, {"contractsApiClient": client, "tenantId": "org", "byCode": true,
			"roles": [{"roleId": "supplier", "name": "Supplier"}]})
		let select = null
		tryVerify(function() {
			select = findItem(dialogView, function(item) { return item.objectName === "ContractPartyTenantSelect" })
			return select !== null
		}, 3000, "The dialog opens")
		verify(!select.visible)
		wait(50)
		compare(client.reads.length, 0)
	}

	// The button says what it does: a party is added, or the role of a chosen one is changed
	function test_theButtonNamesTheAction() {
		const client = createTemporaryObject(clientComp, testCase)
		const dialogView = createTemporaryObject(dialogViewComp, testCase.parent)
		const dialog = openDialog(client, dialogView)
		compare(okName(dialog), "Add party")
		ModalDialogManager.closeDialog()

		ModalDialogManager.openDialog(dialogComp, {"contractsApiClient": client, "tenantId": "org", "fixedTenantId": "p1", "fixedTenantName": "Partner",
			"roles": [{"roleId": "supplier", "name": "Supplier"}], "initialRoleId": "supplier"})
		let fixed = null
		tryVerify(function() {
			fixed = findItem(dialogView, function(item) { return item.fixedTenantId === "p1" && item.buttonsModel !== undefined })
			return fixed !== null && fixed.buttonsModel.count > 0
		}, 3000, "The dialog opens")
		compare(okName(fixed), "Change role")
		verify(okEnabled(fixed))
	}
}
