import QtQuick 2.15

/*!
	\qmltype TableCellSelectionManager
	\inqmlmodule imtcontrols
	\brief The cells of a table picked for copying: single cells, rectangles and whole columns, also apart from each other.

	The commands of a table work on its rows, this one only says what to copy. Without picked cells the selected rows
	are copied with all visible columns. Only the rows the table holds are copied, so a page of a collection.

	A click picks the cell and selects its row. While cells are picked by clicks and arrows alone, the selected rows
	follow them (followsRows). A drag, a column or a cell added to them picks cells only and leaves the rows as they are.

	Ctrl adds to the picked cells, Shift extends the last area. The keyboard works from the cursor cell: Ctrl with an
	arrow moves it alone, Ctrl+Space adds or removes its column, Ctrl+Enter the cell. Escape goes back to the rows.
*/
QtObject {
	id: root

	property var table: null

	/*!
		\qmlproperty bool active
		True while cells are picked.
	*/
	property bool active: false

	//! The picked cells were clicked or reached by arrows: the selected rows are the rows of these cells.
	property bool followsRows: false

	//! The last area is made of whole columns, picked by their headers or Ctrl+Space.
	property bool wholeColumns: false

	//! Changes with every change of the picked cells, for bindings to the functions below.
	property int revision: 0

	// The picked rows of every column with picked cells: column id -> [[first row, last row], ...], ascending
	property var picked: ({})

	//! The rows and columns with picked cells; the columns are in the order of the table.
	property int firstRow: -1
	property int lastRow: -1
	property var columnIds: []

	// The last area is laid over the cells picked before it, so extending it does not touch them
	property var pickedBefore: ({})
	property bool isAreaAdded: true
	property var areaColumnIds: []
	property int areaFirstRow: -1
	property int areaLastRow: -1

	property int anchorRow: -1
	property string anchorColumnId: ""

	//! The cell the keyboard works from; it is shown while cells are picked.
	property int cursorRow: -1
	property string cursorColumnId: ""
	property real cursorLeft: 0
	property real cursorWidth: 0

	// The rows the cells were picked in: tells a refresh of the same rows from other rows
	property var pickedElements: null

	signal selectionChanged()

	/* ---------- Columns of the table ---------- */

	function getVisibleColumnIds(){
		let result = []
		if (!root.table || !root.table.headers){
			return result
		}

		for (let i = 0; i < root.table.headers.getItemsCount(); i++){
			if (root.table.getColumnWidth(i) > 0){
				result.push(root.table.getHeaderId(i))
			}
		}

		return result
	}

	//! The visible column at x, counted from the left edge of the first column; the nearest one outside of them.
	function getColumnIdAt(x){
		let result = ""
		let right = 0
		for (let i = 0; i < root.table.headers.getItemsCount(); i++){
			let width = root.table.getColumnWidth(i)
			if (width > 0){
				result = root.table.getHeaderId(i)
				right += width
				if (x < right){
					return result
				}
			}
		}

		return result
	}

	function getColumnRange(fromColumnId, toColumnId){
		let visibleIds = root.getVisibleColumnIds()
		let from = visibleIds.indexOf(fromColumnId)
		let to = visibleIds.indexOf(toColumnId)
		if (from < 0 || to < 0){
			return []
		}

		return visibleIds.slice(Math.min(from, to), Math.max(from, to) + 1)
	}

	/* ---------- Ranges of rows ---------- */

	function removeRows(ranges, first, last){
		let result = []
		for (let i = 0; i < ranges.length; i++){
			if (ranges[i][0] < first){
				result.push([ranges[i][0], Math.min(ranges[i][1], first - 1)])
			}
			if (ranges[i][1] > last){
				result.push([Math.max(ranges[i][0], last + 1), ranges[i][1]])
			}
		}

		return result
	}

	function addRows(ranges, first, last){
		let result = []
		for (let i = 0; i < ranges.length; i++){
			if (ranges[i][1] < first - 1 || ranges[i][0] > last + 1){
				result.push(ranges[i])
			}
			else{
				first = Math.min(first, ranges[i][0])
				last = Math.max(last, ranges[i][1])
			}
		}
		result.push([first, last])
		result.sort(function(a, b){ return a[0] - b[0] })

		return result
	}

	/* ---------- What is picked ---------- */

	function isCellSelected(row, columnId){
		let ranges = root.active ? root.picked[columnId] : undefined
		if (!ranges){
			return false
		}

		for (let i = 0; i < ranges.length; i++){
			if (row >= ranges[i][0] && row <= ranges[i][1]){
				return true
			}
		}

		return false
	}

	function isRowInSelection(row){
		if (!root.active || row < root.firstRow || row > root.lastRow){
			return false
		}

		for (let i = 0; i < root.columnIds.length; i++){
			if (root.isCellSelected(row, root.columnIds[i])){
				return true
			}
		}

		return false
	}

	//! The whole column is picked.
	function isColumnSelected(columnId){
		let ranges = root.active ? root.picked[columnId] : undefined
		if (!ranges || ranges.length !== 1){
			return false
		}

		// The only cell of a column is not the column
		return ranges[0][0] === 0 && ranges[0][1] === root.table.elementsCount - 1 && (root.wholeColumns || root.table.elementsCount > 1)
	}

	function isSingleCell(){
		return root.active && root.columnIds.length === 1 && root.firstRow === root.lastRow
	}

	function getPickedRows(){
		let result = []
		for (let i = root.firstRow; root.active && i <= root.lastRow; i++){
			if (root.isRowInSelection(i)){
				result.push(i)
			}
		}

		return result
	}

	//! The picked cells of a row for painting: neighbours together, with the edges where the picked cells end.
	function getRowSegments(row){
		let result = []
		if (!root.isRowInSelection(row)){
			return result
		}

		let left = 0
		let last = null
		for (let i = 0; i < root.table.headers.getItemsCount(); i++){
			let width = root.table.getColumnWidth(i)
			if (width <= 0){
				continue
			}

			let columnId = root.table.getHeaderId(i)
			if (root.isCellSelected(row, columnId)){
				let hasTopEdge = !root.isCellSelected(row - 1, columnId)
				let hasBottomEdge = !root.isCellSelected(row + 1, columnId)
				if (last && last.hasTopEdge === hasTopEdge && last.hasBottomEdge === hasBottomEdge){
					last.width += width
				}
				else{
					if (last){
						last.hasRightEdge = false
					}
					last = {"left": left, "width": width, "hasLeftEdge": last === null, "hasRightEdge": true, "hasTopEdge": hasTopEdge, "hasBottomEdge": hasBottomEdge}
					result.push(last)
				}
			}
			else{
				last = null
			}
			left += width
		}

		return result
	}

	/* ---------- Picking ---------- */

	// Lays the last area over the cells picked before it
	function setArea(columnIds, fromRow, toRow){
		root.areaColumnIds = columnIds
		root.areaFirstRow = Math.min(fromRow, toRow)
		root.areaLastRow = Math.max(fromRow, toRow)

		let result = {}
		for (let id in root.pickedBefore){
			result[id] = root.pickedBefore[id]
		}
		for (let i = 0; i < columnIds.length; i++){
			let ranges = result[columnIds[i]] || []
			result[columnIds[i]] = root.isAreaAdded
				? root.addRows(ranges, root.areaFirstRow, root.areaLastRow)
				: root.removeRows(ranges, root.areaFirstRow, root.areaLastRow)
		}
		root.setPicked(result)
	}

	function setPicked(picked){
		let columnIds = root.getVisibleColumnIds().filter(function(id){ return picked[id] !== undefined && picked[id].length > 0 })
		if (columnIds.length === 0 || root.table.elementsCount === 0){
			root.clear()
			return
		}

		let firstRow = root.table.elementsCount - 1
		let lastRow = 0
		for (let i = 0; i < columnIds.length; i++){
			let ranges = picked[columnIds[i]]
			firstRow = Math.min(firstRow, ranges[0][0])
			lastRow = Math.max(lastRow, ranges[ranges.length - 1][1])
		}

		root.picked = picked
		root.columnIds = columnIds
		root.firstRow = firstRow
		root.lastRow = lastRow
		root.pickedElements = root.table.elements
		root.active = true
		root.revision++
		root.selectionChanged()
	}

	function setCursor(row, columnId){
		root.cursorRow = row
		root.cursorColumnId = columnId
		root.updateCursorGeometry()
	}

	function updateCursorGeometry(){
		let left = 0
		for (let i = 0; i < root.table.headers.getItemsCount(); i++){
			let width = root.table.getColumnWidth(i)
			if (root.table.getHeaderId(i) === root.cursorColumnId){
				root.cursorLeft = left
				root.cursorWidth = width
				return
			}
			left += width
		}
	}

	//! The widths of the columns changed.
	function updateGeometry(){
		root.updateCursorGeometry()
		root.revision++
	}

	//! Starts an area with a cell. isAdded: beside the picked cells; a cell picked already starts taking cells away.
	function startArea(row, columnId, isAdded){
		let isTaken = isAdded && root.isCellSelected(row, columnId)
		root.pickedBefore = isAdded && root.active ? root.picked : {}
		root.isAreaAdded = !isTaken
		root.wholeColumns = false
		root.followsRows = false
		root.anchorRow = row
		root.anchorColumnId = columnId
		root.setCursor(row, columnId)
		root.setArea([columnId], row, row)
	}

	function startCells(row, columnId){
		root.startArea(row, columnId, false)
	}

	//! Extends the last area from the cell it was started at.
	function extendCells(row, columnId){
		if (root.wholeColumns){
			// From columns to cells: from the cursor cell on
			root.startCells(root.cursorRow, root.cursorColumnId)
		}

		let columnIds = root.getColumnRange(root.anchorColumnId, columnId)
		let isSame = root.areaFirstRow === Math.min(root.anchorRow, row) && root.areaLastRow === Math.max(root.anchorRow, row)
			&& root.areaColumnIds.join("\n") === columnIds.join("\n")
		root.setCursor(row, columnId)
		if (!isSame){
			root.setArea(columnIds, root.anchorRow, row)
		}
	}

	function setColumnArea(columnIds){
		root.wholeColumns = true
		root.followsRows = false
		root.setArea(columnIds, 0, root.table.elementsCount - 1)
	}

	// The cursor of picked columns stays in its row, or goes to the first row in the view
	function moveCursorToColumn(columnId){
		root.setCursor(root.active && root.cursorRow >= 0 ? root.cursorRow : root.table.getFirstRowInView(), columnId)
	}

	function selectColumn(columnId){
		root.moveCursorToColumn(columnId)
		root.anchorColumnId = columnId
		root.pickedBefore = {}
		root.isAreaAdded = true
		root.setColumnArea([columnId])
	}

	//! Adds the column to the picked cells or takes it away. A cell that was only clicked is not kept beside it.
	function toggleColumn(columnId){
		if (!root.active || (root.followsRows && root.isSingleCell())){
			root.selectColumn(columnId)
			return
		}

		let isTaken = root.isColumnSelected(columnId)
		root.moveCursorToColumn(columnId)
		root.anchorColumnId = columnId
		root.pickedBefore = root.picked
		root.isAreaAdded = !isTaken
		root.setColumnArea([columnId])
	}

	//! Picks the columns between the last one clicked and this one.
	function extendToColumn(columnId){
		if (!root.active || !root.wholeColumns){
			root.selectColumn(columnId)
			return
		}

		root.moveCursorToColumn(columnId)
		root.isAreaAdded = true
		root.setColumnArea(root.getColumnRange(root.anchorColumnId, columnId))
	}

	//! A click on a header; false when it does not pick columns, as a plain click sorts.
	function onHeaderClicked(columnId, modifiers){
		if (modifiers & Qt.ShiftModifier){
			root.extendToColumn(columnId)
			return true
		}

		if (modifiers & Qt.ControlModifier){
			root.toggleColumn(columnId)
			return true
		}

		return false
	}

	/*!
		A click on a cell. Returns true when the click selects the row too, as in a table without cell selection;
		false when it is only about cells or the rows were set here.
	*/
	function onCellClicked(row, columnId, button, modifiers){
		if (button === Qt.RightButton){
			// The menu of the right button copies the picked cells
			if (!root.isCellSelected(row, columnId)){
				root.startCells(row, columnId)
				root.followsRows = true
			}

			return true
		}

		let isShift = (modifiers & Qt.ShiftModifier) !== 0
		let isControl = (modifiers & Qt.ControlModifier) !== 0
		if (!isShift && !isControl){
			root.startCells(row, columnId)
			root.followsRows = true

			return true
		}

		// Rows were selected without cells: the click goes on with them
		if (!root.active){
			return true
		}

		let isFollowing = root.followsRows
		if (isShift){
			root.extendCells(row, columnId)
		}
		else{
			root.startArea(row, columnId, true)
		}

		if (isFollowing){
			root.followsRows = root.active
			root.selectRowsOfCells()
		}

		return false
	}

	// The current row, the last one in the list, is the one of the cursor: the table scrolls to it
	function selectRowsOfCells(){
		if (!root.table.selectable){
			return
		}

		let rows = root.getPickedRows()
		if (rows.length <= 1 || !root.table.isMultiSelect){
			if (rows.length === 0){
				root.table.resetSelection()
			}
			else{
				root.table.select(rows.indexOf(root.cursorRow) >= 0 ? root.cursorRow : rows[0])
			}

			return
		}

		if (root.cursorRow < root.anchorRow){
			rows.reverse()
		}
		let position = rows.indexOf(root.cursorRow)
		if (position >= 0){
			rows.splice(position, 1)
			rows.push(root.cursorRow)
		}
		root.table.selectionManager.selectMultiple(rows)
	}

	function clear(){
		if (!root.active){
			return
		}

		root.active = false
		root.followsRows = false
		root.wholeColumns = false
		root.picked = {}
		root.pickedBefore = {}
		root.areaColumnIds = []
		root.areaFirstRow = -1
		root.areaLastRow = -1
		root.firstRow = -1
		root.lastRow = -1
		root.columnIds = []
		root.pickedElements = null
		root.revision++
		root.selectionChanged()
	}

	//! The table got new rows: the cells stay picked only when their rows are the same ones, as after a refresh.
	function onRowsReplaced(){
		if (!root.active){
			return
		}

		if (root.hasSameRows(root.pickedElements, root.table.elements)){
			root.pickedElements = root.table.elements
		}
		else{
			root.clear()
		}
	}

	function hasSameRows(previousElements, elements){
		if (!previousElements || !elements || !previousElements.getItemsCount || !elements.getItemsCount){
			return false
		}

		let count = elements.getItemsCount()
		let previousCount = previousElements.getItemsCount()
		// Picked to the last row: a column would not be whole with other rows below
		if (count <= root.lastRow || (root.lastRow === previousCount - 1 && count !== previousCount)){
			return false
		}

		for (let i = root.firstRow; i <= root.lastRow; i++){
			let id = elements.getData("id", i)
			if (id === undefined || id !== previousElements.getData("id", i)){
				return false
			}
		}

		return true
	}

	/* ---------- Keyboard ---------- */

	//! Handles a key of the cells; the keys left unaccepted belong to the rows.
	function onKeysEvent(event){
		if (event.modifiers & (Qt.AltModifier | Qt.MetaModifier)){
			return
		}

		if (event.key === Qt.Key_Menu || (event.key === Qt.Key_F10 && (event.modifiers & Qt.ShiftModifier))){
			event.accepted = root.table.openContextMenu()
			return
		}

		if (root.active){
			root.onCellsKey(event)
		}
		else if (event.key === Qt.Key_Left || event.key === Qt.Key_Right){
			root.enterCells(event)
		}
	}

	// From the rows to the cells: to the last cell when its row is the current one, else to the edge of the row
	function enterCells(event){
		let visibleIds = root.getVisibleColumnIds()
		if (visibleIds.length === 0 || root.table.elementsCount === 0){
			return
		}

		event.accepted = true

		let row = root.table.selectionManager.focusedIndex
		if (row < 0 || row >= root.table.elementsCount){
			row = root.cursorRow >= 0 && root.cursorRow < root.table.elementsCount ? root.cursorRow : root.table.getFirstRowInView()
		}

		let columnId = event.key === Qt.Key_Right ? visibleIds[0] : visibleIds[visibleIds.length - 1]
		if (row === root.cursorRow && visibleIds.indexOf(root.cursorColumnId) >= 0){
			columnId = root.cursorColumnId
		}
		root.moveToCell(row, columnId)
	}

	// One cell alone, with its row
	function moveToCell(row, columnId){
		root.startCells(row, columnId)
		root.followsRows = true
		root.selectRowsOfCells()
		root.table.showCursorCell()
	}

	function onCellsKey(event){
		let isShift = (event.modifiers & Qt.ShiftModifier) !== 0
		let isControl = (event.modifiers & Qt.ControlModifier) !== 0

		if (event.key === Qt.Key_Escape){
			root.clear()
			event.accepted = true
			return
		}

		// Delete removes the selected rows: not when they are others than those of the picked cells
		if (event.key === Qt.Key_Delete){
			event.accepted = !root.followsRows
			return
		}

		if (event.key === Qt.Key_Space){
			root.onSpaceKey(isShift, isControl)
			event.accepted = true
			return
		}

		if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter) && isControl){
			root.toggleCursor(function(){ root.startArea(root.cursorRow, root.cursorColumnId, true) })
			event.accepted = true
			return
		}

		let visibleIds = root.getVisibleColumnIds()
		let lastRowIndex = root.table.elementsCount - 1
		let lastColumn = visibleIds.length - 1
		let row = root.cursorRow
		let column = visibleIds.indexOf(root.cursorColumnId)
		// Ctrl+Shift extends to the edge
		let step = isControl && isShift ? Math.max(lastRowIndex, lastColumn) + 1 : 1
		let isCursorOnly = isControl && !isShift

		if (event.key === Qt.Key_Left){
			column -= step
		}
		else if (event.key === Qt.Key_Right){
			column += step
		}
		else if (event.key === Qt.Key_Up){
			row -= step
		}
		else if (event.key === Qt.Key_Down){
			row += step
		}
		else if (event.key === Qt.Key_PageUp && !isControl){
			row -= root.table.getPageStep()
		}
		else if (event.key === Qt.Key_PageDown && !isControl){
			row += root.table.getPageStep()
		}
		else if (event.key === Qt.Key_Home){
			column = 0
			row = isControl ? 0 : row
			isCursorOnly = false
		}
		else if (event.key === Qt.Key_End){
			column = lastColumn
			row = isControl ? lastRowIndex : row
			isCursorOnly = false
		}
		else{
			return
		}

		event.accepted = true

		row = Math.max(0, Math.min(row, lastRowIndex))
		let columnId = visibleIds[Math.max(0, Math.min(column, lastColumn))]
		if (isCursorOnly){
			root.followsRows = false
			root.setCursor(row, columnId)
		}
		else if (isShift && root.wholeColumns){
			root.extendToColumn(columnId)
			root.setCursor(row, columnId)
		}
		else if (isShift){
			root.extendCells(row, columnId)
			if (root.followsRows){
				root.selectRowsOfCells()
			}
		}
		else{
			root.moveToCell(row, columnId)
		}
		root.table.showCursorCell()
	}

	// Adds or takes away at the cursor; when nothing is left, the cursor cell stays to go on from
	function toggleCursor(toggle){
		let row = root.cursorRow
		let columnId = root.cursorColumnId
		toggle()
		if (!root.active){
			root.startCells(row, columnId)
		}
	}

	// Ctrl: the column of the cursor, Shift: the whole rows, alone: back to the rows
	function onSpaceKey(isShift, isControl){
		let row = root.cursorRow
		let columnId = root.cursorColumnId
		if (isControl && (root.wholeColumns || root.isColumnSelected(columnId))){
			root.toggleCursor(function(){ root.toggleColumn(columnId) })
		}
		else if (isControl){
			// All columns of the area the cursor is in
			let columnIds = root.areaColumnIds.indexOf(columnId) >= 0 ? root.areaColumnIds : [columnId]
			root.pickedBefore = root.isSingleCell() ? {} : root.picked
			root.isAreaAdded = true
			root.anchorColumnId = columnId
			root.setColumnArea(columnIds)
		}
		else if (isShift){
			root.pickWholeRows()
		}
		else{
			root.clear()
			root.table.select(row)
		}
	}

	function pickWholeRows(){
		let ranges = []
		for (let i = 0; i < root.columnIds.length; i++){
			let columnRanges = root.picked[root.columnIds[i]]
			for (let j = 0; j < columnRanges.length; j++){
				ranges = root.addRows(ranges, columnRanges[j][0], columnRanges[j][1])
			}
		}

		let result = {}
		let visibleIds = root.getVisibleColumnIds()
		for (let i = 0; i < visibleIds.length; i++){
			result[visibleIds[i]] = ranges
		}
		root.wholeColumns = false
		root.setPicked(result)
	}

	//! All cells of the page; all rows too, unless the cells are picked apart from them.
	function selectAll(){
		if (root.table.elementsCount === 0){
			return
		}

		if (root.active){
			let isFollowing = root.followsRows
			let visibleIds = root.getVisibleColumnIds()
			root.pickedBefore = {}
			root.isAreaAdded = true
			root.wholeColumns = false
			root.anchorRow = 0
			root.anchorColumnId = visibleIds[0]
			root.setArea(visibleIds, 0, root.table.elementsCount - 1)
			if (isFollowing){
				root.selectRowsOfCells()
			}
		}
		else if (root.table.isMultiSelect && root.table.selectable){
			let rows = []
			for (let i = 0; i < root.table.elementsCount; i++){
				rows.push(i)
			}
			root.table.selectionManager.selectMultiple(rows)
		}
	}

	/* ---------- Copying ---------- */

	function getRowsToCopy(){
		if (root.active){
			return root.getPickedRows()
		}

		let result = root.table.getSelectedIndexes().slice()
		result.sort(function(a, b){ return a - b })

		return result
	}

	function getColumnsToCopy(){
		return root.active ? root.columnIds : root.getVisibleColumnIds()
	}

	// As spreadsheets write a cell: in quotes only when its text would break the rows and columns
	function escapeCell(text){
		let result = text.replace(/\r\n?/g, "\n")
		if (/[\t\n]/.test(result) || result.charAt(0) === "\""){
			result = "\"" + result.replace(/"/g, "\"\"") + "\""
		}

		return result
	}

	//! The picked cells as text: tabs between the columns, line breaks between the rows.
	function getText(withHeaders){
		let rows = root.getRowsToCopy()
		let columnIds = root.getColumnsToCopy()
		if (rows.length === 0 || columnIds.length === 0){
			return ""
		}

		let columnIndexes = []
		let names = []
		for (let i = 0; i < columnIds.length; i++){
			let columnIndex = root.table.getHeaderIndex(columnIds[i])
			columnIndexes.push(columnIndex)
			names.push(root.escapeCell(root.table.getHeaderName(columnIndex)))
		}

		let lines = []
		if (withHeaders){
			lines.push(names.join("\t"))
		}

		for (let i = 0; i < rows.length; i++){
			let cells = []
			for (let j = 0; j < columnIndexes.length; j++){
				// Cells apart from each other keep their rows and columns, the places between them stay empty
				let isCopied = !root.active || root.isCellSelected(rows[i], columnIds[j])
				cells.push(isCopied ? root.escapeCell(root.table.getCellText(rows[i], columnIndexes[j])) : "")
			}
			lines.push(cells.join("\t"))
		}

		return lines.join("\n")
	}
}
