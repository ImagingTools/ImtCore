// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import QtTest 1.12
import com.imtcore.imtqml 1.0
import imtcontrols 1.0
import imtcolgui 1.0

// The tags cell marks the rows of the system documents with the system icon
TestCase {
	id: testCase

	name: "TableCellTagsDelegate"
	when: windowShown

	Component {
		id: tableComp

		Table {
			width: 800
			height: 400
		}
	}

	Component {
		id: modelComp

		TreeItemModel {
		}
	}

	Component {
		id: tagsCellComp

		TableCellTagsDelegate {
		}
	}

	function createHeaders(){
		let headers = createTemporaryObject(modelComp, testCase)
		let index = headers.insertNewItem()
		headers.setData("id", "name", index)
		headers.setData("name", "Name", index)

		return headers
	}

	// A system document the user reads, a system document the superuser changes and a document of a space
	function createElements(){
		let elements = createTemporaryObject(modelComp, testCase)
		let rows = [["Rules", true, "View"], ["Templates", true, "Owner"], ["Pump", false, "Owner"]]
		for (let i = 0; i < rows.length; i++){
			let index = elements.insertNewItem()
			elements.setData("name", rows[i][0], index)
			elements.setData("isSystem", rows[i][1], index)
			elements.setData("sharingAccess", rows[i][2], index)
		}

		return elements
	}

	function findByObjectName(item, name){
		if (!item){
			return null
		}
		if (item.objectName === name){
			return item
		}
		for (let i = 0; i < item.children.length; i++){
			let found = findByObjectName(item.children[i], name)
			if (found){
				return found
			}
		}

		return null
	}

	function rowIcon(table, row){
		let rowItem = table.elementsList.itemAtIndex(row)

		return rowItem ? findByObjectName(rowItem, "SystemDocumentIcon") : null
	}

	function test_systemRowsGetTheIcon(){
		let table = createTemporaryObject(tableComp, testCase.parent)
		table.headers = createHeaders()
		table.setColumnContentById("name", tagsCellComp)
		table.elements = createElements()

		tryVerify(function(){ return rowIcon(table, 0) !== null && rowIcon(table, 1) !== null && rowIcon(table, 2) !== null }, 3000, "cells created")

		verify(rowIcon(table, 0).visible)
		verify(rowIcon(table, 1).visible)
		verify(!rowIcon(table, 2).visible)

		compare(rowIcon(table, 0).parent.systemRowEditable, false)
		compare(rowIcon(table, 1).parent.systemRowEditable, true)
	}
}
