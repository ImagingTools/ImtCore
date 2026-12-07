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
}