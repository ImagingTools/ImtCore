// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import QtTest 1.12
import Acf 1.0
import imtcontrols 1.0
import imtauthgui 1.0

TestCase {
	id: testCase
	name: "ContractReferenceDialog"
	when: windowShown

	Component {
		id: clientComp
		ContractsApiClient {
			property var reads: []
			function fetchContractPage(tenantId, request, callback) {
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
		ContractReferenceDialog {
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

	// The other sent contracts are searched on the server, a portion at a time; the one chosen is the result
	function test_searchesTheOtherSentContractsOnTheServer() {
		const client = createTemporaryObject(clientComp, testCase)
		const dialogView = createTemporaryObject(dialogViewComp, testCase.parent)
		ModalDialogManager.openDialog(dialogComp, {"contractsApiClient": client, "tenantId": "org", "excludedContractId": "c1"})

		let dialog = null
		tryVerify(function() {
			dialog = findItem(dialogView, function(item) { return item.excludedContractId !== undefined && item.contractsApiClient !== undefined })
			return dialog !== null && dialog.contentItem !== null
		}, 3000, "The dialog opens")
		verify(!okEnabled(dialog), "Nothing is chosen yet")
		compare(client.reads.length, 0, "Nothing is read before the choice opens")

		const select = findItem(dialogView, function(item) { return item.objectName === "ContractReferenceSelect" })
		verify(select !== null)
		select.openPopup()
		tryVerify(function() { return client.reads.length > 0 }, 3000, "The choice reads the first portion")

		const read = client.reads[client.reads.length - 1]
		compare(read.tenant, "org")
		verify(read.request.sentOnly)
		compare(read.request.excludedContractId, "c1")
		verify(!read.request.myGroupsOnly)
		compare(read.request.offset, 0)
		compare(read.request.count, 20)
		read.respond({"contracts": [{"id": "c2", "number": "K-2", "name": "Frame"}, {"id": "c3", "number": "K-3", "name": "Other"}], "totalCount": 2}, "")
		compare(select.dataProvider.items.length, 2)
		compare(select.dataProvider.items[0].title, "K-2 Frame")

		let row = null
		tryVerify(function() {
			row = findItem(dialogView, function(item) { return item.objectName === "FilterableSelectItem_0" })
			return row !== null && row.visible && row.width > 0
		}, 3000, "The rows are shown")
		// The list lays its rows out when it is polished: a click before that hits the old place (Qt 6.11)
		waitForRendering(row)
		mouseClick(row)

		const content = dialog.contentItem
		tryCompare(content, "contractId", "c2")
		compare(content.contractNumber, "K-2")
		compare(content.contractName, "Frame")
		compare(content.referenceType, "Related")
		verify(okEnabled(dialog))
	}
}
