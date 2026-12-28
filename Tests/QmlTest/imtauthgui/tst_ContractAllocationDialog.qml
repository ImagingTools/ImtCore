// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import QtTest 1.12
import Acf 1.0
import imtcontrols 1.0
import imtauthgui 1.0

TestCase {
	id: testCase
	name: "ContractAllocationDialog"
	when: windowShown

	// The catalog of the product holds permissions of the authorization server the contract cannot give
	Component {
		id: tenantClientComp
		QtObject {
			property var allPermissions: [
				{"groupId": "Administration", "groupName": "Administration", "entries": [{"permissionId": "/Users/View", "displayName": "View users"}]},
				{"groupId": "Accounts", "groupName": "Accounts", "entries": [{"permissionId": "/Accounts/View", "displayName": "View accounts"},
					{"permissionId": "/Accounts/Edit", "displayName": "Edit accounts"}]}]
			signal allPermissionsReceived()
			function fetchAllPermissions() {}
		}
	}

	Component {
		id: contractsClientComp
		ContractsApiClient {
			property var reads: []
			function fetchGrantablePermissions(tenantId, callback) {
				reads.push({tenant: tenantId, respond: callback})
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
		ContractAllocationDialog {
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

	function open(contractsClient, partnerRoleIds, templateRoles) {
		const tenantClient = createTemporaryObject(tenantClientComp, testCase)
		const dialogView = createTemporaryObject(dialogViewComp, testCase.parent)
		ModalDialogManager.openDialog(dialogComp, {"partners": [{"tenantId": "p1", "tenantName": "Beta", "roleIds": partnerRoleIds || []}],
			"templateRoles": templateRoles || [],
			"tenantApiClient": tenantClient, "contractsApiClient": contractsClient, "tenantId": "org"})
		let table = null
		tryVerify(function() {
			table = findItem(dialogView, function(item) { return item.rebuildFromFlatArray !== undefined && item.emptyText !== undefined })
			return table !== null
		}, 3000, "The dialog opens")
		return table
	}

	// The dialog offers what the server gives: the permissions of the authorization server in the catalog are left out
	function test_offersOnlyThePermissionsTheServerAllowsToGive() {
		const client = createTemporaryObject(contractsClientComp, testCase)
		const table = open(client)
		tryVerify(function() { return client.reads.length === 1 }, 3000, "The scope is read when the dialog opens")
		compare(client.reads[0].tenant, "org")
		compare(table.__ids.indexOf("/Accounts/View"), -1, "Nothing is offered before the server answers")
		compare(table.emptyText, "Loading...")

		client.reads[0].respond({"permissionIds": ["/Accounts/View", "/Accounts/Edit"]}, "")
		verify(table.__ids.indexOf("/Accounts/View") >= 0)
		verify(table.__ids.indexOf("/Accounts/Edit") >= 0)
		compare(table.__ids.indexOf("/Users/View"), -1, "A permission the server refuses is not offered")
	}

	// The permissions chosen one by one stay a choice beside the template of the role
	function test_theOwnChoiceIsOffered() {
		let isSource = function(item) { return item.name === "Permissions" && item.currentIndex !== undefined && item.model !== undefined }
		const client = createTemporaryObject(contractsClientComp, testCase)
		open(client)
		let source = findItem(ModalDialogManager.activeView, isSource)
		verify(source !== null)
		compare(source.model.getItemsCount(), 1)
		compare(source.currentIndex, 0)
		compare(ModalDialogManager.topItem.contentItem.templateRoleId, "")
		cleanup()

		open(client, ["customer"], [{"roleId": "customer", "name": "Customer", "templatePermissionIds": ["/Accounts/View"]}])
		source = findItem(ModalDialogManager.activeView, isSource)
		compare(source.model.getItemsCount(), 2)
		compare(ModalDialogManager.topItem.contentItem.templateRoleId, "customer")
		compare(ModalDialogManager.topItem.contentItem.permissionIds.length, 1)
		source.currentIndex = 1
		compare(ModalDialogManager.topItem.contentItem.templateRoleId, "")
		compare(ModalDialogManager.topItem.contentItem.permissionIds.length, 0)
	}

	function test_aFailedReadIsShown() {
		const client = createTemporaryObject(contractsClientComp, testCase)
		const table = open(client)
		tryVerify(function() { return client.reads.length === 1 }, 3000)
		client.reads[0].respond(null, "Access denied")
		compare(table.emptyText, "Access denied")
		compare(table.__ids.indexOf("/Users/View"), -1)
	}

	function okButton(dialog) {
		for (let i = 0; i < dialog.buttonsModel.count; i++) {
			if (dialog.buttonsModel.get(i).id === Enums.ok)
				return dialog.buttonsModel.get(i)
		}
		return null
	}

	// The button says how many permissions go; a date that has passed stops them, with the reason
	function test_theButtonCountsThePermissionsAndTheEndIsChecked() {
		const client = createTemporaryObject(contractsClientComp, testCase)
		open(client)
		const dialog = ModalDialogManager.topItem
		tryVerify(function() { return client.reads.length === 1 }, 3000)
		client.reads[0].respond({"permissionIds": ["/Accounts/View", "/Accounts/Edit"]}, "")
		const content = dialog.contentItem
		compare(okButton(dialog).name, "Give")
		verify(!okButton(dialog).enabled, "Nothing is chosen yet")

		content.permissionIds = ["/Accounts/View", "/Accounts/Edit"]
		compare(okButton(dialog).name, "Give 2 permission(s)")
		verify(okButton(dialog).enabled)

		content.untilIsPast = true
		content.permissionIds = content.permissionIds.slice()
		verify(!okButton(dialog).enabled, "A passed date is no end")
		const note = findItem(dialog, function(item) { return item.objectName === "AllocationUntilPast" })
		verify(note !== null && note.visible)

		content.checkUntil()
		verify(!content.untilIsPast, "An empty date gives while the contract is in force")
		verify(okButton(dialog).enabled)
	}
}
