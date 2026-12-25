// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import QtTest 1.12
import Acf 1.0
import imtcolgui 1.0

TestCase {
	id: testCase

	name: "ArrayFilterableSelectDataProvider"

	Component {
		id: providerComp

		ArrayFilterableSelectDataProvider {
			pageSize: 2
			sourceItems: [{"id": "operator", "title": "Operator", "description": "Runs the devices"},
				{"id": "viewer", "title": "Viewer", "description": "Reads the reports"},
				{"id": "auditor", "title": "Auditor", "description": "Reads the log"}]
		}
	}

	Component {
		id: popupComp

		FilterableSelectPopup {
		}
	}

	function __ids(items) {
		var ids = []
		for (var i = 0; i < items.length; i++)
			ids.push(items[i].id)
		return ids
	}

	// The filter matches the title or the description, case insensitive, and the items come by pages
	function test_filterAndPages(){
		let provider = createTemporaryObject(providerComp, testCase)
		provider.fetch("")
		compare(__ids(provider.items), ["operator", "viewer"])
		verify(provider.hasMore)
		provider.fetchMore()
		compare(__ids(provider.items), ["operator", "viewer", "auditor"])

		provider.fetch("READS")
		compare(__ids(provider.items), ["viewer", "auditor"])
		provider.fetch("oper")
		compare(__ids(provider.items), ["operator"])
		verify(!provider.hasMore)
	}

	// Preselected items are resolved from the array
	function test_selectedItemsAreResolved(){
		let provider = createTemporaryObject(providerComp, testCase)
		provider.setPreselectedIds(["auditor", "unknown"])
		compare(provider.getSelectedItemText("auditor"), "Auditor")
	}

	function test_removePartialSelection(){
		let provider = createTemporaryObject(providerComp, testCase, {"multiSelect": true})
		let popup = createTemporaryObject(popupComp, testCase.parent, {"dataProvider": provider})
		provider.setPreselectedIds(["viewer"], ["auditor"])

		popup.__handleRemoveSelectedItem("auditor")
		compare(provider.getSelectedIds(), ["viewer"])
		compare(provider.getPartialIds(), [])
		compare(provider.getSelectedItemText("auditor"), "")
		compare(provider.getSelectedItemText("viewer"), "Viewer")

		popup.__handleRemoveSelectedItem("viewer")
		compare(provider.getSelectedIds(), [])
	}

	// A row taken already is ticked and marked, and stays out of the selection whatever is clicked
	function test_aLockedRowIsNotChanged(){
		let provider = createTemporaryObject(providerComp, testCase, {"multiSelect": true, "pageSize": 50})
		let popup = createTemporaryObject(popupComp, testCase.parent, {"dataProvider": provider, "showCheckBox": true,
			"lockedIds": {"viewer": true}, "lockedText": "Already assigned"})
		popup.started()
		let row = null
		tryVerify(function(){ row = findChild(popup, "FilterableSelectItem_1"); return row !== null }, 3000)
		verify(row.locked)
		verify(row.ticked)
		verify(findChild(row, "FilterableSelectLockedMark").visible)
		let other = findChild(popup, "FilterableSelectItem_0")
		verify(!other.locked)
		verify(!other.ticked)
		verify(!findChild(other, "FilterableSelectLockedMark").visible)

		popup.handleItemClick("viewer", 1)
		compare(provider.getSelectedIds(), [])
		popup.focusedIndex = 1
		popup.__handleKeyboardActivation()
		compare(provider.getSelectedIds(), [], "Neither the keyboard changes it")
		popup.handleItemClick("operator", 0)
		compare(provider.getSelectedIds(), ["operator"])
	}

	function test_partialSelectionToggles(){
		let provider = createTemporaryObject(providerComp, testCase, {"multiSelect": true})
		let popup = createTemporaryObject(popupComp, testCase.parent, {"dataProvider": provider})
		provider.fetch("")
		provider.setPreselectedIds([], ["operator"])

		popup.handleItemClick("operator", 0)
		verify(provider.isItemSelected("operator"))
		verify(!provider.isItemPartial("operator"))

		provider.setPreselectedIds([], ["operator"])
		popup.__handleToggleSelectedItem("operator")
		verify(provider.isItemSelected("operator"))
		verify(!provider.isItemPartial("operator"))
		popup.__handleToggleSelectedItem("operator")
		verify(!provider.isItemSelected("operator"))
	}

	function test_reviewAcrossSearches(){
		let provider = createTemporaryObject(providerComp, testCase, {"multiSelect": true})
		let popup = createTemporaryObject(popupComp, testCase.parent, {"dataProvider": provider})
		provider.fetch("")
		popup.handleItemClick("operator", 0)
		provider.fetch("auditor")
		popup.handleItemClick("auditor", 0)
		compare(__ids(popup.displayItems), ["auditor"])

		popup.selectionOnly = true
		compare(__ids(popup.displayItems), ["operator", "auditor"])
		compare(popup.getItemText(0), "Operator")
		popup.handleItemClick(popup.getItemId(1), 1)
		compare(__ids(popup.displayItems), ["operator"])
		compare(provider.getSelectedIds(), ["operator"])

		popup.selectionOnly = false
		compare(__ids(popup.displayItems), ["auditor"])
		verify(!provider.isItemSelected("auditor"))
	}

	function test_removeSingleSelection(){
		let provider = createTemporaryObject(providerComp, testCase)
		let popup = createTemporaryObject(popupComp, testCase.parent, {"dataProvider": provider})
		provider.setPreselectedIds(["auditor"])
		popup.__handleRemoveSelectedItem("auditor")
		compare(provider.getSelectedIds(), [])
	}
}