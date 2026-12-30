# Copying cells of a table

A `CollectionView` with `cellSelectionEnabled: true` lets the user pick cells or columns, with the mouse or the
keyboard, and copy them into Excel or another spreadsheet. The option is off by default: the view then works as if
there was no such function.

## For the user

### Mouse

| Action | Result |
|---|---|
| Click on a cell | picks the cell, a frame shows it; its row is selected for the commands |
| Ctrl+click on a cell | adds the cell or takes it away |
| Shift+click on a cell | extends the last picked cells to it |
| Drag | picks a rectangle of cells; outside of the list the rows scroll |
| Ctrl+drag | adds one more rectangle |
| Ctrl+click on a header | adds or takes away the column |
| Shift+click on a header | extends from the column clicked last |
| Ctrl+C | copies the picked cells, without them the selected rows |
| Right click on a cell or a header | menu with **Copy** and **Copy with headers** |

A column and one more cell: Ctrl+click on the header, then Ctrl+click on the cell.

### Keyboard

After a click the keys move the current cell. Without a picked cell they work on the rows, as in every table; Left or
Right goes to the cells, Esc goes back.

| Key | Among the cells | Among the rows |
|---|---|---|
| Arrows, Page Up, Page Down | moves the current cell, its row is selected | Up, Down: moves the current row; Left, Right: to the cells |
| Home, End | first, last column | first, last row |
| Ctrl+Home, Ctrl+End | first, last cell of the page | first, last row |
| Shift + these keys | extends the cells, or the columns when whole columns are picked | extends the rows |
| Ctrl+Shift+arrow | extends the cells to the edge | |
| Ctrl+arrow | moves the current cell and leaves the picked ones | |
| Ctrl+Enter | adds or takes away the current cell | |
| Ctrl+Space | adds or takes away the column of the current cell | adds or removes the row |
| Shift+Space | picks the whole rows of the picked cells | |
| Space | back to the rows with the current one | selects the row |
| Ctrl+A | all cells of the page | all rows |
| Ctrl+C, Ctrl+Insert | copies the picked cells | copies the selected rows |
| Menu key, Shift+F10 | context menu, copies the picked cells | context menu of the row |
| Delete | removes the selected row after a question, but only while the rows follow the cells | removes the selected rows after a question |
| Esc | back to the rows, they stay selected | |

Columns apart from each other: Ctrl+Space on the first one, Ctrl+Right to the next one, Ctrl+Space again.

### Rules

- **Cells and rows.** While cells are picked by clicks and arrows alone, the selected rows are the rows of these
  cells, so several rows for a command are selected with Ctrl and Shift as before. After a drag, a column or a cell
  added to them the rows stay as they are, and Delete does nothing.
- **Whole rows.** To copy the selected rows with all columns press Shift+Space or Esc before Ctrl+C.
- **Cells apart from each other** keep their rows and columns when pasted, the places between them are empty. Rows and
  columns without picked cells are left out.
- A cell that was only clicked is dropped when a column is picked after it.
- A plain click on a header still sorts. The column settings are in the menu of the header.
- A finger scrolls the list, only a mouse picks cells by dragging.
- Only the rows of the current page are copied. The whole collection is a matter of the export.
- Hidden columns are left out, the columns keep the order of the table.
- A refresh keeps the picked cells while their rows stay the same. Another page, order or filter drops them.

The text is copied as the cells show it and is not changed for the spreadsheet. Excel therefore treats it as typed:
a text that starts with `=` becomes a formula, leading zeros are lost. Format the target cells as text before
pasting when this matters.

## For the developer

`CollectionView` and every other table based on `TableBase` have the option:

```qml
RemoteCollectionView {
    cellSelectionEnabled: true
}
```

While it is on, a click frames a cell, Ctrl+C copies it, a mouse drag picks cells instead of scrolling the rows, and a
right click on a header opens a menu, where the column settings are the last item.

`TableCellSelectionManager` holds the picked cells as ranges of rows per column, handles their keys and makes the text:
tabs between the columns, line breaks between the rows, quotes around a cell with a tab or a line break.
`TableBase.copyCells(withHeaders)` puts it on the clipboard.

### Columns with their own content

Rows out of the view have no cells, so the text is taken from the model and not from the cells. `TableBase.getCellText()`
knows plain values, columns of the type `DateTime` and links (`name`). A column that shows something else than its
value, for example the name of a status, needs a function next to its content:

```qml
onHeadersChanged: {
    table.setColumnContentById("status", statusCellComp)
    table.setColumnTextFunction("status", container.getStatusText)
}

function getStatusText(value, rowIndex){
    return value === "Open" ? qsTr("Open") : qsTr("Closed")
}
```

Use the same function in the cell, then the cell and the copy cannot differ.
