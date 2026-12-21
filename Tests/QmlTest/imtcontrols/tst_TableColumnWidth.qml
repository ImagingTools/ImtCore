import QtQuick 2.12
import QtTest 1.12
import com.imtcore.imtqml 1.0
import imtcontrols 1.0

/**
	The share of the width a column of a table is given; the other columns divide what is left.
*/
TestCase {
	id: testCase

	name: "TableColumnWidth"
	when: windowShown

	Component {
		id: tableComp

		Table {
			width: 1000
			height: 400
		}
	}

	Component {
		id: modelComp

		TreeItemModel {
		}
	}

	function createTable(){
		let headers = createTemporaryObject(modelComp, testCase)
		let ids = ["name", "state", "since"]
		for (let i = 0; i < ids.length; ++i){
			let index = headers.insertNewItem()
			headers.setData("id", ids[i], index)
			headers.setData("name", ids[i], index)
		}
		let table = createTemporaryObject(tableComp, testCase.parent)
		verify(table)
		table.headers = headers
		tryVerify(function(){ return table.widthDecoratorDynamic.getItemsCount() === 3 }, 3000, "The columns get their widths")
		return table
	}

	function columnWidth(table, headerId){
		return table.widthDecoratorDynamic.getData("Width", table.getHeaderIndex(headerId))
	}

	function test_aColumnTakesItsShare(){
		let table = createTable()
		let tableWidth = table.elementsList.width
		verify(tableWidth > 0)
		fuzzyCompare(columnWidth(table, "name"), tableWidth / 3, 1, "Without a share the columns are equal")

		table.setColumnWidthPercent("name", 50)
		fuzzyCompare(columnWidth(table, "name"), tableWidth / 2, 1)
		fuzzyCompare(columnWidth(table, "state"), tableWidth / 4, 1, "The others divide the rest")
		fuzzyCompare(columnWidth(table, "since"), tableWidth / 4, 1)

		table.setColumnWidthPercent("name", -1)
		fuzzyCompare(columnWidth(table, "name"), tableWidth / 3, 1, "The column is given back to the automatic width")
	}

	function test_anUnknownColumnChangesNothing(){
		let table = createTable()
		let before = columnWidth(table, "name")
		table.setColumnWidthPercent("missing", 50)
		compare(columnWidth(table, "name"), before)
	}
}
