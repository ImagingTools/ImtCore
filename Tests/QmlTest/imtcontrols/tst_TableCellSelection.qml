// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import QtTest 1.12
import com.imtcore.imtqml 1.0
import imtcontrols 1.0

/**
	Picking the cells and the columns of a table and copying them as text for a spreadsheet.
*/
TestCase {
	id: testCase

	// The window takes this size; a drag that starts out of the window does not reach the table
	width: 900
	height: 400

	name: "TableCellSelection"
	when: windowShown

	Component {
		id: tableComp

		Table {
			width: 900
			height: 300
			hasSort: true
			cellSelectionEnabled: true
		}
	}

	Component {
		id: modelComp

		TreeItemModel {
		}
	}

	Component {
		id: chartComp

		GraphicsView {
			width: 100
			height: 100
		}
	}

	Component {
		id: spyComp

		SignalSpy {
		}
	}

	Component {
		id: pasteComp

		TextEdit {
			textFormat: TextEdit.PlainText
		}
	}

	function createHeaders(){
		let headers = createTemporaryObject(modelComp, testCase)
		let ids = [["name", "Name"], ["state", "State"], ["since", "Since"]]
		for (let i = 0; i < ids.length; i++){
			let index = headers.insertNewItem()
			headers.setData("id", ids[i][0], index)
			headers.setData("name", ids[i][1], index)
		}

		return headers
	}

	function createElements(count, prefix){
		let elements = createTemporaryObject(modelComp, testCase)
		for (let i = 0; i < count; i++){
			let index = elements.insertNewItem()
			elements.setData("id", prefix + i, index)
			elements.setData("name", "Name " + i, index)
			elements.setData("state", "S" + i, index)
			elements.setData("since", i, index)
		}

		return elements
	}

	function createTable(count){
		let table = createTemporaryObject(tableComp, testCase.parent)
		table.headers = createHeaders()
		table.elements = createElements(count, "row")
		tryVerify(function(){ return table.widthDecoratorDynamic.getItemsCount() === 3 && table.elementsList.itemAtIndex(0) !== null }, 3000, "rows created")
		wait(50)

		return table
	}

	function columnX(table, columnIndex){
		let x = 0
		for (let i = 0; i < columnIndex; i++){
			x += table.getColumnWidth(i)
		}

		return x + table.getColumnWidth(columnIndex) / 2
	}

	function rowY(table, row){
		return row * table.itemHeight + table.itemHeight / 2
	}

	function drag(table, fromRow, fromColumn, toRow, toColumn, modifiers){
		let keys = modifiers === undefined ? Qt.NoModifier : modifiers
		let list = table.elementsList
		let x = columnX(table, fromColumn)
		let y = rowY(table, fromRow)
		mousePress(list, x, y, Qt.LeftButton, keys)
		mouseMove(list, x + 7, y + 7, -1, Qt.LeftButton, keys)
		mouseMove(list, columnX(table, toColumn), rowY(table, toRow), -1, Qt.LeftButton, keys)
		mouseRelease(list, columnX(table, toColumn), rowY(table, toRow), Qt.LeftButton, keys)
	}

	function clickHeader(table, headerId, button, modifiers){
		let header = findChild(table, headerId)
		verify(header, "header " + headerId)
		mouseClick(header, header.width / 2, header.height / 2, button, modifiers)
	}

	function clipboardText(){
		let field = createTemporaryObject(pasteComp, testCase)
		field.paste()

		return field.text
	}

	function test_dragPicksARectangle(){
		let table = createTable(5)
		let clicked = createTemporaryObject(spyComp, testCase, {"target": table, "signalName": "clicked"})
		let contentY = table.contentY

		drag(table, 1, 0, 3, 1)

		verify(table.cellSelectionManager.active)
		compare(table.cellSelectionManager.getText(false), "Name 1\tS1\nName 2\tS2\nName 3\tS3")
		compare(table.contentY, contentY, "the list does not scroll")
		compare(table.getSelectedIndexes().length, 0, "the rows stay unselected")
		compare(clicked.count, 0, "the drag is not a click")
		verify(table.elementsList.itemAtIndex(2).hasSelectedCells)
		verify(!table.elementsList.itemAtIndex(4).hasSelectedCells)
	}

	function test_dragBackwards(){
		let table = createTable(5)
		drag(table, 3, 2, 2, 1)
		compare(table.cellSelectionManager.getText(false), "S2\t2\nS3\t3")
	}

	function test_dragKeepsTheSelectedRows(){
		let table = createTable(5)
		table.select(4)
		drag(table, 0, 0, 1, 0)
		compare(table.getSelectedIndexes(), [4])
		compare(table.cellSelectionManager.getText(false), "Name 0\nName 1")
	}

	function test_dragOutsideScrollsToRowsOutOfTheView(){
		let table = createTable(60)
		let list = table.elementsList
		let x = columnX(table, 0)
		mousePress(list, x, rowY(table, 1))
		mouseMove(list, x + 7, rowY(table, 1) + 7)
		mouseMove(list, x, list.height + 200)
		tryVerify(function(){ return table.cellSelectionManager.lastRow === 59 }, 10000, "the list scrolls to its end")
		mouseRelease(list, x, list.height + 200)

		compare(table.cellSelectionManager.firstRow, 1)
		let lines = table.cellSelectionManager.getText(false).split("\n")
		compare(lines.length, 59)
		compare(lines[0], "Name 1")
		compare(lines[58], "Name 59")

		let contentY = table.contentY
		wait(120)
		compare(table.contentY, contentY, "the scrolling ends with the drag")
	}

	function test_noPickingWhenDisabled(){
		let table = createTable(5)
		table.cellSelectionEnabled = false
		drag(table, 1, 0, 3, 1)
		verify(!table.cellSelectionManager.active)
		clickHeader(table, "state", Qt.LeftButton, Qt.ControlModifier)
		verify(!table.cellSelectionManager.active)
	}

	function test_headerClicks(){
		let table = createTable(3)
		let sorted = createTemporaryObject(spyComp, testCase, {"target": table, "signalName": "sortingChanged"})

		clickHeader(table, "state", Qt.LeftButton, Qt.NoModifier)
		compare(sorted.count, 1, "a plain click sorts")
		verify(!table.cellSelectionManager.active)

		clickHeader(table, "since", Qt.LeftButton, Qt.ControlModifier)
		clickHeader(table, "name", Qt.LeftButton, Qt.ControlModifier)
		compare(sorted.count, 1, "Ctrl does not sort")
		compare(table.cellSelectionManager.getText(false), "Name 0\t0\nName 1\t1\nName 2\t2", "in the order of the table")
		verify(findChild(table, "name").columnSelected)
		verify(!findChild(table, "state").columnSelected)

		clickHeader(table, "since", Qt.LeftButton, Qt.ControlModifier)
		compare(table.cellSelectionManager.columnIds, ["name"])

		clickHeader(table, "name", Qt.LeftButton, Qt.ControlModifier)
		verify(!table.cellSelectionManager.active, "the last column is given back")

		clickHeader(table, "name", Qt.LeftButton, Qt.ControlModifier)
		clickHeader(table, "since", Qt.LeftButton, Qt.ShiftModifier)
		compare(table.cellSelectionManager.columnIds, ["name", "state", "since"])
		compare(sorted.count, 1, "Shift does not sort")
	}

	function test_headerRightClickTellsThePlace(){
		let table = createTable(3)
		let menu = createTemporaryObject(spyComp, testCase, {"target": table, "signalName": "headerRightMouseClicked"})
		clickHeader(table, "state", Qt.RightButton, Qt.NoModifier)
		compare(menu.count, 1)
		compare(menu.signalArguments[0][0], "state")
		verify(menu.signalArguments[0][1] > 0)
	}

	function test_clickPicksTheCellAndTheRow(){
		let table = createTable(5)
		clickCell(table, 3, 1)
		compare(text(table), "S3", "Ctrl+C copies the clicked cell")
		compare(table.getSelectedIndexes(), [3], "the commands work on its row")

		drag(table, 0, 0, 1, 1)
		mouseClick(table.elementsList, columnX(table, 0), rowY(table, 0), Qt.RightButton)
		compare(text(table), "Name 0\tS0\nName 1\tS1", "the menu copies the picked cells")
		compare(table.getSelectedIndexes(), [0], "the commands of the menu work on the row")

		mouseClick(table.elementsList, columnX(table, 1), rowY(table, 4), Qt.RightButton)
		compare(text(table), "S4", "another cell is meant")
		compare(table.getSelectedIndexes(), [4])

		clickCell(table, 2, 2)
		compare(text(table), "2")
	}

	function test_escapeGoesBackToTheRows(){
		let table = createTable(5)
		clickCell(table, 1, 1)
		clickCell(table, 3, 1, Qt.ControlModifier)
		compare(text(table), "S1\nS3")
		keyClick(Qt.Key_Escape)
		verify(!table.cellSelectionManager.active)
		compare(text(table), "Name 1\tS1\t1\nName 3\tS3\t3", "the rows stay selected and are copied whole")
	}

	// Several rows for a command: the clicks work on them as before, the cells go along
	function test_clicksKeepSelectingRows(){
		let table = createTable(6)
		clickCell(table, 1, 0)
		clickCell(table, 4, 1, Qt.ControlModifier)
		compare(table.getSelectedIndexes().slice().sort(), [1, 4])
		compare(text(table), "Name 1\t\n\tS4", "every cell in its row and column")

		clickCell(table, 1, 2, Qt.ControlModifier)
		compare(table.getSelectedIndexes().slice().sort(), [1, 4], "a second cell of a row does not drop the row")
		clickCell(table, 1, 2, Qt.ControlModifier)
		clickCell(table, 1, 0, Qt.ControlModifier)
		compare(table.getSelectedIndexes(), [4], "without its cells the row is dropped")
		clickCell(table, 4, 1, Qt.ControlModifier)
		compare(table.getSelectedIndexes().length, 0)
		verify(!table.cellSelectionManager.active)

		clickCell(table, 4, 0)
		clickCell(table, 2, 1, Qt.ShiftModifier)
		compare(table.getSelectedIndexes(), [4, 3, 2])
		compare(text(table), "Name 2\tS2\nName 3\tS3\nName 4\tS4")
	}

	function test_cellBesideAColumn(){
		let table = createTable(4)
		table.select(0)
		clickHeader(table, "since", Qt.LeftButton, Qt.ControlModifier)
		clickCell(table, 2, 0, Qt.ControlModifier)
		compare(text(table), "\t0\n\t1\nName 2\t2\n\t3")
		compare(table.cellSelectionManager.getText(true).split("\n")[0], "Name\tSince")
		compare(table.getSelectedIndexes(), [0], "the rows stay")
		verify(findChild(table, "since").columnSelected)
		verify(!findChild(table, "name").columnSelected)

		clickCell(table, 2, 0, Qt.ControlModifier)
		compare(text(table), "0\n1\n2\n3", "a second click takes the cell away")

		clickCell(table, 1, 2, Qt.ControlModifier)
		compare(text(table), "0\n2\n3", "also a cell of the column")
		verify(!findChild(table, "since").columnSelected)

		clickHeader(table, "state", Qt.LeftButton, Qt.ControlModifier)
		compare(text(table), "S0\t0\nS1\t\nS2\t2\nS3\t3")
	}

	function test_aClickedCellIsNotKeptBesideAColumn(){
		let table = createTable(3)
		clickCell(table, 1, 0)
		clickHeader(table, "since", Qt.LeftButton, Qt.ControlModifier)
		compare(text(table), "0\n1\n2")
	}

	function test_ctrlDragAddsARectangle(){
		let table = createTable(6)
		drag(table, 0, 0, 1, 0)
		drag(table, 3, 1, 4, 2, Qt.ControlModifier)
		compare(text(table), "Name 0\t\t\nName 1\t\t\n\tS3\t3\n\tS4\t4")
		compare(table.getSelectedIndexes().length, 0)
		drag(table, 5, 0, 5, 0)
		compare(text(table), "Name 5", "without Ctrl it starts anew")
	}

	function test_cellsApartByTheKeyboard(){
		let table = createTable(4)
		clickCell(table, 0, 0)
		press([[Qt.Key_Space, Qt.ControlModifier], [Qt.Key_Right, Qt.ControlModifier], [Qt.Key_Down, Qt.ControlModifier], [Qt.Key_Return, Qt.ControlModifier]])
		compare(text(table), "Name 0\t\nName 1\tS1\nName 2\t\nName 3\t", "a column and one more cell")
		press([[Qt.Key_Down, Qt.ShiftModifier]])
		compare(text(table), "Name 0\t\nName 1\tS1\nName 2\tS2\nName 3\t", "Shift extends the last area")
		compare(table.getSelectedIndexes(), [0], "the rows stay")
	}

	function test_edgesOfThePickedCells(){
		let table = createTable(4)
		drag(table, 0, 0, 1, 1)
		clickCell(table, 2, 1, Qt.ControlModifier)
		let segments = table.cellSelectionManager.getRowSegments(1)
		compare(segments.length, 2, "the edges differ")
		verify(segments[0].hasBottomEdge && !segments[1].hasBottomEdge)
		verify(segments[0].hasLeftEdge && !segments[0].hasRightEdge && segments[1].hasRightEdge)
		compare(table.cellSelectionManager.getRowSegments(3).length, 0)
	}

	function test_withoutCellsTheSelectedRowsAreCopied(){
		let table = createTable(5)
		compare(table.copyCells(false), false, "nothing to copy")
		table.selectionManager.selectMultiple([3, 1])
		compare(table.cellSelectionManager.getText(false), "Name 1\tS1\t1\nName 3\tS3\t3", "in the order of the table")
		compare(table.cellSelectionManager.getText(true), "Name\tState\tSince\nName 1\tS1\t1\nName 3\tS3\t3")
	}

	function test_hiddenColumnsAreNotCopied(){
		let table = createTable(2)
		table.widthDecorator.setData("Width", 0, 1)
		table.widthDecorator.setData("WidthPercent", 0, 1)
		table.setWidth()
		table.select(1)
		compare(table.cellSelectionManager.getText(true), "Name\tSince\nName 1\t1")

		clickHeader(table, "name", Qt.LeftButton, Qt.ControlModifier)
		clickHeader(table, "since", Qt.LeftButton, Qt.ShiftModifier)
		compare(table.cellSelectionManager.columnIds, ["name", "since"])
		compare(table.cellSelectionManager.getRowSegments(0).length, 1, "nothing is seen between them")
	}

	function test_textWithTabsBreaksAndQuotes(){
		let table = createTable(1)
		let manager = table.cellSelectionManager
		compare(manager.escapeCell("5\" pipe"), "5\" pipe")
		compare(manager.escapeCell("a\tb"), "\"a\tb\"")
		compare(manager.escapeCell("a\r\nb \"c\""), "\"a\nb \"\"c\"\"\"")
		compare(manager.escapeCell("\"a\" b"), "\"\"\"a\"\" b\"")
		compare(manager.escapeCell(""), "")
	}

	function test_textOfColumns(){
		let table = createTable(2)
		let link = createTemporaryObject(modelComp, testCase)
		link.setData("name", "Ann")
		table.elements.setData("state", link, 0)
		table.headers.setData("valueType", "DateTime", 2)
		table.elements.setData("since", "2026-12-28T10:00:00Z", 0)
		table.setColumnTextFunction("name", function(value, rowIndex){ return value + "/" + rowIndex })

		compare(table.getCellText(0, 0), "Name 0/0", "the function of the column")
		compare(table.getCellText(0, 1), "Ann", "the name of a link")
		compare(table.getCellText(0, 2), Functions.dateTimeText("2026-12-28T10:00:00Z"), "a time as the cell shows it")
		compare(table.getCellText(5, 0), "/5", "no such row")
	}

	function test_refreshKeepsTheCellsOfTheSameRows(){
		let table = createTable(5)
		drag(table, 1, 0, 2, 0)

		let refreshed = createElements(6, "row")
		refreshed.setData("name", "Renamed", 1)
		table.elements = refreshed
		verify(table.cellSelectionManager.active)
		compare(table.cellSelectionManager.getText(false), "Renamed\nName 2", "the new values")

		table.elements = createElements(5, "other")
		verify(!table.cellSelectionManager.active, "other rows")

		drag(table, 1, 0, 2, 0)
		table.headers = createHeaders()
		verify(!table.cellSelectionManager.active, "other columns")
	}

	function press(keys){
		for (let i = 0; i < keys.length; i++){
			keyClick(keys[i][0], keys[i][1] === undefined ? Qt.NoModifier : keys[i][1])
		}
	}

	function clickCell(table, row, column, modifiers){
		mouseClick(table.elementsList, columnX(table, column), rowY(table, row), Qt.LeftButton, modifiers === undefined ? Qt.NoModifier : modifiers)
	}

	function text(table){
		return table.cellSelectionManager.getText(false)
	}

	function test_keysOfTheRowsStay(){
		let table = createTable(5)
		clickCell(table, 1, 0)
		press([[Qt.Key_Down]])
		compare(table.getSelectedIndexes(), [2], "the row follows the cell")
		press([[Qt.Key_Down, Qt.ShiftModifier]])
		compare(table.getSelectedIndexes(), [2, 3])
		compare(text(table), "Name 2\nName 3")

		press([[Qt.Key_Escape], [Qt.Key_End]])
		compare(table.getSelectedIndexes(), [4])
		press([[Qt.Key_Home]])
		compare(table.getSelectedIndexes(), [0])
		press([[Qt.Key_Down]])
		compare(table.getSelectedIndexes(), [1])
		verify(!table.cellSelectionManager.active, "without a cell the keys work on the rows alone")
		press([[Qt.Key_End, Qt.ShiftModifier]])
		compare(table.getSelectedIndexes(), [1, 2, 3, 4])
	}

	function test_keysWithoutAClick(){
		let table = createTable(5)
		table.elementsList.forceActiveFocus()
		press([[Qt.Key_Down]])
		compare(table.getSelectedIndexes(), [0], "the first key goes to the first row")
		press([[Qt.Key_Right]])
		compare(text(table), "Name 0")
		press([[Qt.Key_Right]])
		compare(text(table), "S0")
	}

	function test_arrowsMoveTheCell(){
		let table = createTable(5)
		clickCell(table, 1, 1)
		press([[Qt.Key_Right]])
		compare(text(table), "1")
		press([[Qt.Key_Right]])
		compare(text(table), "1", "the last column is the edge")
		press([[Qt.Key_Down], [Qt.Key_Left]])
		compare(text(table), "S2")
		press([[Qt.Key_Home]])
		compare(text(table), "Name 2")
		press([[Qt.Key_End]])
		compare(text(table), "2")
		press([[Qt.Key_Home, Qt.ControlModifier]])
		compare(text(table), "Name 0")
		press([[Qt.Key_End, Qt.ControlModifier]])
		compare(text(table), "4")
		compare(table.getSelectedIndexes(), [4])
	}

	function test_shiftExtendsTheCells(){
		let table = createTable(5)
		clickCell(table, 1, 0)
		press([[Qt.Key_Right, Qt.ShiftModifier], [Qt.Key_Down, Qt.ShiftModifier]])
		compare(text(table), "Name 1\tS1\nName 2\tS2")
		press([[Qt.Key_Up, Qt.ShiftModifier], [Qt.Key_Up, Qt.ShiftModifier]])
		compare(text(table), "Name 0\tS0\nName 1\tS1", "to the other side of the first cell")
		press([[Qt.Key_Down, Qt.ControlModifier | Qt.ShiftModifier], [Qt.Key_Right, Qt.ControlModifier | Qt.ShiftModifier]])
		compare(text(table), "Name 1\tS1\t1\nName 2\tS2\t2\nName 3\tS3\t3\nName 4\tS4\t4", "Ctrl+Shift goes to the edges")
	}

	function test_columnsApartByTheKeyboard(){
		let table = createTable(3)
		clickCell(table, 1, 0)
		press([[Qt.Key_Space, Qt.ControlModifier]])
		compare(table.cellSelectionManager.columnIds, ["name"])

		press([[Qt.Key_Right, Qt.ControlModifier], [Qt.Key_Right, Qt.ControlModifier]])
		compare(table.cellSelectionManager.columnIds, ["name"], "Ctrl moves the cursor alone")
		compare(table.cellSelectionManager.cursorColumnId, "since")

		press([[Qt.Key_Space, Qt.ControlModifier]])
		compare(text(table), "Name 0\t0\nName 1\t1\nName 2\t2")
		keyClick(Qt.Key_C, Qt.ControlModifier)
		compare(clipboardText(), "Name 0\t0\nName 1\t1\nName 2\t2")

		press([[Qt.Key_Space, Qt.ControlModifier]])
		compare(table.cellSelectionManager.columnIds, ["name"], "and gives the column back")

		press([[Qt.Key_Left, Qt.ControlModifier], [Qt.Key_Left, Qt.ControlModifier], [Qt.Key_Space, Qt.ControlModifier]])
		verify(table.cellSelectionManager.active, "the cursor stays without a column")
		compare(text(table), "Name 1")
	}

	function test_shiftExtendsTheColumns(){
		let table = createTable(3)
		clickCell(table, 1, 0)
		press([[Qt.Key_Space, Qt.ControlModifier], [Qt.Key_Right, Qt.ShiftModifier]])
		verify(table.cellSelectionManager.wholeColumns)
		compare(table.cellSelectionManager.columnIds, ["name", "state"])
		press([[Qt.Key_Down]])
		compare(text(table), "S2", "an arrow alone goes back to one cell")
	}

	function test_columnRangeIsAddedWithCtrlShift(){
		let table = createTable(2)
		clickHeader(table, "since", Qt.LeftButton, Qt.ControlModifier)
		clickHeader(table, "name", Qt.LeftButton, Qt.ControlModifier)
		clickHeader(table, "state", Qt.LeftButton, Qt.ControlModifier | Qt.ShiftModifier)
		compare(table.cellSelectionManager.columnIds, ["name", "state", "since"])
	}

	function test_rowsAndAllCells(){
		let table = createTable(3)
		clickCell(table, 1, 1)
		press([[Qt.Key_Space, Qt.ShiftModifier]])
		compare(text(table), "Name 1\tS1\t1", "Shift+Space takes the whole row")
		press([[Qt.Key_A, Qt.ControlModifier]])
		compare(text(table), "Name 0\tS0\t0\nName 1\tS1\t1\nName 2\tS2\t2")
		compare(table.getSelectedIndexes().slice().sort(), [0, 1, 2], "the rows go along")

		table.select(1)
		drag(table, 0, 0, 0, 0)
		press([[Qt.Key_A, Qt.ControlModifier]])
		compare(table.cellSelectionManager.columnIds.length, 3)
		compare(table.getSelectedIndexes(), [1], "not with cells picked apart from them")
	}

	function test_deleteAndTheRows(){
		let table = createTable(3)
		let event = {"key": Qt.Key_Delete, "modifiers": Qt.NoModifier, "accepted": false}
		clickCell(table, 1, 1)
		table.handleKey(event)
		verify(!event.accepted, "Delete removes the row of the clicked cell, as before")

		drag(table, 0, 0, 0, 1)
		table.handleKey(event)
		verify(event.accepted, "the picked cells are not in the row Delete would remove")
	}

	function test_shiftClickExtendsTheCells(){
		let table = createTable(5)
		table.select(0)
		drag(table, 1, 0, 1, 0)
		clickCell(table, 3, 1, Qt.ShiftModifier)
		compare(text(table), "Name 1\tS1\nName 2\tS2\nName 3\tS3")
		compare(table.getSelectedIndexes(), [0], "the rows stay")
	}

	function test_keysScrollToTheCell(){
		let table = createTable(200)
		clickCell(table, 0, 0)
		for (let i = 0; i < 12; i++){
			keyClick(Qt.Key_PageDown)
		}
		let row = table.cellSelectionManager.cursorRow
		verify(row > 50)
		verify(table.elementsList.itemAtIndex(row) !== null, "the row of the cursor is in the view")
		keyClick(Qt.Key_Down)
		compare(table.cellSelectionManager.cursorRow, row + 1, "the keys still work when the clicked row is gone")
		press([[Qt.Key_Home, Qt.ControlModifier | Qt.ShiftModifier]])
		compare(table.cellSelectionManager.firstRow, 0)
		compare(table.contentY, table.originY)
	}

	function test_keysWhenDisabled(){
		let table = createTable(3)
		table.cellSelectionEnabled = false
		clickCell(table, 1, 0)
		press([[Qt.Key_Right], [Qt.Key_Space, Qt.ControlModifier]])
		verify(!table.cellSelectionManager.active)
		press([[Qt.Key_Down]])
		verify(!table.cellSelectionManager.active)
		compare(clickHeaderSorts(table), 1)
	}

	function clickHeaderSorts(table){
		let sorted = createTemporaryObject(spyComp, testCase, {"target": table, "signalName": "sortingChanged"})
		clickHeader(table, "state", Qt.LeftButton, Qt.NoModifier)

		return sorted.count
	}

	// Two shortcuts of the same keys answer none: a chart left on a hidden page must not keep its own
	function test_aHiddenChartDoesNotTakeTheKeys(){
		let chart = createTemporaryObject(chartComp, testCase.parent, {"visible": false})
		verify(chart)
		let table = createTable(3)
		clickCell(table, 1, 1)
		keyClick(Qt.Key_C, Qt.ControlModifier)
		compare(clipboardText(), "S1")
	}

	function test_shortcutCopiesToTheClipboard(){
		let table = createTable(3)
		table.elements.setData("name", "two\nlines", 1)
		drag(table, 0, 0, 1, 1)
		keyClick(Qt.Key_C, Qt.ControlModifier)
		compare(clipboardText(), "Name 0\tS0\n\"two\nlines\"\tS1")
	}
}
