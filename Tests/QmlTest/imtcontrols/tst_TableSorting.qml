import QtQuick 2.12
import QtTest 1.12
import com.imtcore.imtqml 1.0
import imtcontrols 1.0

/**
	A table whose sorting is cleared returns to the default sorting of its view.
*/
TestCase {
	id: testCase

	name: "TableSorting"
	when: windowShown

	Component {
		id: tableComp

		Table {
			width: 1000
			height: 400
		}
	}

	function test_clearReturnsToTheDefault(){
		let table = createTemporaryObject(tableComp, testCase.parent)
		verify(table)

		table.setSortingInfo("timeStamp", "DESC")
		table.changeSortingInfo("name", "ASC")
		compare(table.currentHeaderId, "name")

		table.clearSortingInfo(true)
		compare(table.currentHeaderId, "timeStamp")
		compare(table.currentSortOrder, "DESC")
	}

	function test_clearWithoutADefault(){
		let table = createTemporaryObject(tableComp, testCase.parent)
		verify(table)

		table.changeSortingInfo("name", "ASC")
		table.clearSortingInfo(true)
		compare(table.currentHeaderId, "")
		compare(table.currentSortOrder, "")
	}
}
