// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import QtTest 1.12
import Acf 1.0
import imtcolgui 1.0
import imtauthgui 1.0

/**
	The assigned items of a user, a group or a role: the picker adds to them, what was assigned stays until it is
	removed in the table.
*/
TestCase {
	id: testCase

	name: "AssignmentsTable"
	when: windowShown

	Component {
		id: tableComp

		AssignmentsTable {
			width: 600
			height: 400
			editable: true
		}
	}

	Component {
		id: editorComp

		ItemSelectElementView {
		}
	}

	function init(){
		failOnWarning(/ReferenceError|TypeError/)
	}

	function directIds(table){
		return table.directItems().map(function(item){ return item.id })
	}

	function test_thePickedItemsAreAddedToTheAssignedOnes(){
		let table = createTemporaryObject(tableComp, testCase.parent)
		table.rows = [{"id": "a", "title": "A", "direct": true, "paths": []}, {"id": "b", "title": "B", "direct": false, "paths": ["Group G"]}]
		let editor = createTemporaryObject(editorComp, testCase, {"lockedItems": table.directItems(), "items": []})

		// The inherited one becomes direct too and keeps its source
		editor.items = [{"id": "b", "name": "B"}, {"id": "c", "name": "C"}]
		table.setDirectItems(editor.lockedItems.concat(editor.items))
		compare(directIds(table), ["a", "b", "c"])
		compare(table.rows.length, 3)
		compare(table.rows[1].paths, ["Group G"])

		// Every pick of the open window taken back: the assigned one stays
		editor.items = []
		table.setDirectItems(editor.lockedItems.concat(editor.items))
		compare(directIds(table), ["a"])
		compare(table.rows.length, 2)
	}

	function test_anItemIsAddedOnce(){
		let table = createTemporaryObject(tableComp, testCase.parent)
		table.setDirectItems([{"id": "a", "name": "A"}, {"id": "a", "name": "A"}, {"id": "n"}])
		compare(directIds(table), ["a", "n"])
		compare(table.rows[1].title, "n", "Without a name the ID is shown")
	}
}
