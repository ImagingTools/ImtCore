// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import QtTest 1.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0
import imtauthgui 1.0

TestCase {
	id: testCase
	name: "PartnerPermissionsDialog"
	when: windowShown

	// Keeps the read and the command to be answered later
	Component {
		id: clientComp
		QtObject {
			property var allPermissions: []
			property var reads: []
			property var commands: []
			signal allPermissionsReceived()
			function fetchAllPermissions() {}
			function fetchPartnerTenant(partnerId, callback) { reads.push({partner: partnerId, respond: callback}) }
			function setPartnerTenantPermissions(partnerId, permissionIds, callback) {
				commands.push({partner: partnerId, permissions: permissionIds.slice().sort(), respond: callback})
			}
		}
	}

	readonly property var catalog: [
		{"groupId": "Administration", "groupName": "Administration", "entries": [{"permissionId": "/Users/View", "displayName": "View users"}]},
		{"groupId": "Devices", "groupName": "Devices", "entries": [{"permissionId": "/Devices/View", "displayName": "View devices"},
			{"permissionId": "/Devices/Edit", "displayName": "Edit devices"}]}]

	Component {
		id: dialogViewComp
		DialogManagerView {
			width: 1000
			height: 800
		}
	}

	Component {
		id: dialogComp
		PartnerPermissionsDialog {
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

	function open(client) {
		const dialogView = createTemporaryObject(dialogViewComp, testCase.parent)
		ModalDialogManager.openDialog(dialogComp, {"apiClient": client, "partnerId": "p1", "partnerName": "Beta"})
		let dialog = null
		tryVerify(function() {
			dialog = findItem(dialogView, function(item) { return item.partnerId !== undefined && item.chosenIds !== undefined })
			return dialog !== null && dialog.contentItem !== null && dialog.buttons !== null && client.reads.length === 1
		}, 3000, "The dialog opens and reads the partner")
		return dialog
	}

	function buildClient() {
		return createTemporaryObject(clientComp, testCase, {allPermissions: testCase.catalog})
	}

	function test_onlyThePermissionsOfTheOrganizationAreOffered() {
		const client = buildClient()
		const dialog = open(client)
		const table = dialog.contentItem.permissionsView
		compare(client.reads[0].partner, "p1")
		compare(table.emptyText, "Loading...")
		client.reads[0].respond({tenantPermissions: ["/Devices/View"], availablePermissions: ["/Devices/View", "/Devices/Edit"]}, "")
		compare(table.getCheckedIds(), ["/Devices/View"])
		verify(table.__ids.indexOf("/Devices/Edit") >= 0)
		compare(table.__ids.indexOf("/Users/View"), -1)
		verify(!dialog.buttons.getButtonState(Enums.save), "Nothing is changed yet")
	}

	// Given permissions are sent at once; the dialog stays open until the server saved them
	function test_givenPermissionsAreSaved() {
		const client = buildClient()
		const dialog = open(client)
		client.reads[0].respond({tenantPermissions: ["/Devices/View"], availablePermissions: ["/Devices/View", "/Devices/Edit"]}, "")
		dialog.contentItem.permissionsView.checkAll()
		verify(dialog.buttons.getButtonState(Enums.save))
		dialog.finished(Enums.save)
		compare(client.commands.length, 1)
		compare(client.commands[0].partner, "p1")
		compare(client.commands[0].permissions, ["/Devices/Edit", "/Devices/View"])
		verify(!dialog.buttons.getButtonState(Enums.save), "One command at a time")
		dialog.finished(Enums.save)
		compare(client.commands.length, 1)

		client.commands[0].respond(null, "Not available")
		compare(ModalDialogManager.count, 1, "A refusal keeps the choice")
		verify(dialog.buttons.getButtonState(Enums.save))
		dialog.finished(Enums.save)
		client.commands[1].respond({success: true}, "")
		tryCompare(ModalDialogManager, "count", 0)
	}

	// What is taken is confirmed first
	function test_takenPermissionsAreConfirmed() {
		const client = buildClient()
		const dialog = open(client)
		client.reads[0].respond({tenantPermissions: ["/Devices/View"], availablePermissions: ["/Devices/View", "/Devices/Edit"]}, "")
		dialog.contentItem.permissionsView.uncheckAll()
		dialog.finished(Enums.save)
		compare(client.commands.length, 0)
		compare(ModalDialogManager.count, 2, "The confirmation is asked")
	}

	// A permission the product has no name for stays with the partner.
	function test_permissionsWithoutARow() {
		const client = buildClient()
		const dialog = open(client)
		client.reads[0].respond({tenantPermissions: ["/Devices/View", "/Hidden/View"],
			availablePermissions: ["/Devices/View", "/Devices/Edit", "/Hidden/View"]}, "")
		verify(!dialog.buttons.getButtonState(Enums.save), "The hidden permissions are no change of the user")
		dialog.contentItem.permissionsView.checkAll()
		compare(dialog.chosenIds().sort(), ["/Devices/Edit", "/Devices/View", "/Hidden/View"])
	}

	function test_revokeOnlyLostPermissions_data() {
		return [
			{tag: "keep visible and unknown", available: ["/Devices/View", "/Hidden/View"]},
			{tag: "no permissions left", available: []}
		]
	}

	function test_revokeOnlyLostPermissions(data) {
		const client = buildClient()
		const dialog = open(client)
		verify(!dialog.buttons.getButtonState(Enums.save))
		client.reads[0].respond({tenantPermissions: ["/Devices/View", "/Hidden/View", "/Devices/Edit"],
			availablePermissions: data.available}, "")
		verify(dialog.buttons.getButtonState(Enums.save), "No other change is needed")
		compare(dialog.chosenIds().sort(), data.available)
		dialog.finished(Enums.save)
		compare(client.commands.length, 0, "The lost permission is taken, which is confirmed")
		compare(ModalDialogManager.count, 2)
	}

	// The names may arrive after the scope, and again after the user began to choose
	function test_theNamesArriveLater() {
		const client = createTemporaryObject(clientComp, testCase)
		const dialog = open(client)
		const table = dialog.contentItem.permissionsView
		client.reads[0].respond({tenantPermissions: ["/Devices/View"], availablePermissions: ["/Devices/View", "/Devices/Edit"]}, "")
		compare(table.getCheckedIds(), [])
		compare(dialog.chosenIds(), ["/Devices/View"], "Nothing is lost without the names")
		client.allPermissions = testCase.catalog
		client.allPermissionsReceived()
		compare(table.getCheckedIds(), ["/Devices/View"])
		table.uncheckAll()
		client.allPermissionsReceived()
		compare(table.getCheckedIds(), [], "The choice stays")
		verify(dialog.buttons.getButtonState(Enums.save))
	}

	function test_missingScopeCannotRevokePermissions() {
		const client = buildClient()
		const dialog = open(client)
		client.reads[0].respond({tenantPermissions: ["/Devices/View"]}, "")
		verify(dialog.readError !== "")
		verify(!dialog.buttons.getButtonState(Enums.save))
		dialog.finished(Enums.save)
		compare(ModalDialogManager.count, 1)
		compare(client.commands.length, 0)
	}

	function test_aFailedReadIsShown() {
		const client = buildClient()
		const dialog = open(client)
		client.reads[0].respond(null, "Organization not found")
		compare(dialog.contentItem.permissionsView.emptyText, "Organization not found")
		verify(!dialog.buttons.getButtonState(Enums.save))
	}
}
