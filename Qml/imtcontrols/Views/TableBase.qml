import QtQuick
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0
import QtQuick.Window 2.2

Rectangle {
	id: tableContainer;
	objectName: "Table"

	color: "transparent";

	property int selectedIndex: -1;
	property int itemHeight: Style.tableRowHeight;
	property int headerHeight: Style.tableHeaderHeight;
	property int headerMinHeight: Style.tableHeaderHeight;
	property int headerGap: 0;

	property bool hasFilter: false;
	property bool hasSort: false;
	property bool checkable: false;
	property bool selectable: true;
	property bool isMultiCheckable: true;
	// The width of the checkbox column of a checkable table; the header and the rows both start their cells after it.
	readonly property int checkColumnWidth: tableContainer.checkable ? 3 * Style.marginM : 0;
	// The first column that is shown; the checkbox column takes the look of its header cell.
	property int firstVisibleColumnIndex: 0;
	property bool canSelectAll: true;
	property bool scrollbarVisible: true;
	property bool showHeaders: true;

	// Tables stripe their rows faintly (VS Code keybindings table); Style.enableTableAlternating turns it off.
	property bool enableAlternating: (Style.enableAlternating === true) || (Style.enableTableAlternating !== undefined ? Style.enableTableAlternating : false);
	property color alternatingColor: Style.tableAlternateRowColor !== undefined ? Style.tableAlternateRowColor : Style.backgroundColor2;
	property color alternatingCellColor: 'transparent';
	property real alternatingOpacity: Style.alternatingOpacity ? Style.alternatingOpacity : 0.05;
	property bool hoverEnabled: (Style.enableHoverEffect !== undefined && Style.enableHoverEffect !== null) ? Style.enableHoverEffect : true;

	property alias separatorVisible: bottomLine.visible;
	property string sortIndicatorIcon: "../../../" +  Style.getIconPath("Icons/Down", Icon.State.On, Icon.Mode.Normal);

	property TableViewParams tableViewParams: TableViewParams {}

	property var headers
	property var defaultHeadersModel: null;

	property TreeItemModel tableDecorator

	property TreeItemModel headerDecorator
	property TreeItemModel cellDecorator
	property TreeItemModel widthDecorator: TreeItemModel{}
	property TreeItemModel widthDecoratorDynamic: TreeItemModel{}

	property alias scrollbarItem: scrollbar;
	property alias scrollbarItemHoriz: scrollHoriz;

	property alias rowDelegate: elementsListObj.delegate;
	property alias elements: elementsListObj.model;
	property alias elementsSpacing: elementsListObj.spacing;

	property alias elementsList: elementsListObj;
	property alias cacheBuffer: elementsListObj.cacheBuffer;
	property alias contentHeight: elementsListObj.contentHeight;
	property real contentHeightTotal: headerHeight + contentHeight + scrollHoriz.visible * (scrollHoriz.secondSize + scrollHoriz.anchors.topMargin)
	property real contentWidth: elementsListObj.contentWidth;
	property alias originX: elementsListObj.originX;
	property alias originY: elementsListObj.originY;
	property alias contentX: elementsListObj.contentX;
	property alias contentY: elementsListObj.contentY;
	property alias elementsListWidth: elementsListObj.width;
	property alias elementsCount: elementsListObj.count;
	property alias reuseItems: elementsListObj.reuseItems

	property alias headerDelegate: headersList.delegate;
	property real headerElementWidth:  (headersList.width)/headersList.count;
	property alias headerElementHeight: headersList.height;

	property alias backgroundElementsColor: elementsBg.color;
	property alias backgroundHeadersColor: headersPanel.color;

	property bool emptyDecorCell: true;

	/*property int */radius: Style.radiusL;

	property int columnCount: 0;

	//
	property string borderColorHorizontal: "transparent";
	property string borderColorVertical: Style.borderColor;
	property int horizontalBorderSize: 0;
	property int verticalBorderSize: 0;
	property int verticalBorderHeight: -1;

	property bool visibleLeftBorderFirst: true;
	property bool visibleRightBorderLast: false;
	property bool visibleTopBorderFirst: false;
	property bool visibleBottomBorderLast: true;

	property bool canSetBorderParams: false;
	property int wrapMode: Text.NoWrap;
	property int elideMode: Text.ElideRight;
	property bool isRightBorder: false;

	property bool isAllItemChecked: false;

	property bool readOnly: false;
	property bool editableHeaderParams: false;
	// Columns a wide table does not show until the user turns them on in its column settings
	property var hiddenHeaderIds: [];
	property bool canFitHeight : false;
	property bool canMoveColumns : false;
	property bool canSwapColumns : true;
	property bool isFrameScrolling : false;
	property int minCellWidth : 30;

	property string currentHeaderId;
	property string currentSortOrder: "ASC";

	// Set by setSortingInfo, clearSortingInfo returns to it
	property string defaultHeaderId;
	property string defaultSortOrder;
	property var nonSortableColumns: [];

	property bool isMultiSelect: true;

	property IndexSelectionManager selectionManager: IndexSelectionManager {
		multiSelect: tableContainer.isMultiSelect
		onSelectionChanged: {
			tableContainer.selectionChanged(selectedIndexes);
		}
	}

	// Cells and columns can be picked with the mouse and the keyboard and copied. A mouse drag then picks cells
	// instead of scrolling the rows. Off: the table works as if there was no such function.
	property bool cellSelectionEnabled: false;

	onCellSelectionEnabledChanged: {
		tableContainer.cellSelectionManager.clear();
	}

	property TableCellSelectionManager cellSelectionManager: TableCellSelectionManager {
		table: tableContainer
	}

	property TableProperties properties: TableProperties {
		onCheckedItemsChanged: {
			tableContainer.isAllItemChecked = tableContainer.isAllChecked();
			tableContainer.checkedItemsChanged();
		}
	}

	//properties for delegate:
	property string borderColorHorizontal_deleg: "transparent";
	property string borderColorVertical_deleg: "transparent";
	property int horizontalBorderSize_deleg: 0;
	property int verticalBorderSize_deleg: 0;

	property bool visibleLeftBorderFirst_deleg: true;
	property bool visibleRightBorderLast_deleg: false;
	property bool visibleTopBorderFirst_deleg: false;
	property bool visibleBottomBorderLast_deleg: true;

	property bool canSetBorderParams_deleg: canSetBorderParams;
	property int wrapMode_deleg: Text.NoWrap;
	property int elideMode_deleg: Text.ElideRight;
	property bool isRightBorder_deleg: false;

	property int textMarginHor_deleg: 8;
	property int textMarginVer_deleg: 8;
	//properties for delegate

	property string maxLengthText: '';

	// The same as the margin of the cells (TableRowDelegateBase): the title stands exactly over its column
	property int textMarginHor: Style.marginS;
	property int textMarginVer: Style.marginM;

	property bool emptyDecor: true;
	property bool emptyDecorHeader: true;

	property var columnContentComps: ({});
	property var columnTextFunctions: ({});
	property var registeredDrawCellFunctions: ({});

	property bool compl: false;

	property bool isFlickable: false;
	property int defaultColumnWidth: Style.sizeHintXXS;

	property  Component cellDelegate

	signal checkedItemsChanged();
	
	/*!
		\qmlsignal selectionChanged(var selection)
		Emitted whenever the selection changes.
		\param selection The array of selected item indexes.
	*/
	signal selectionChanged(var selection);

	signal clicked(int index);
	signal rightButtonMouseClicked(int mouseX, int mouseY);
	signal doubleClicked(string id, int index);
	signal setActiveFocusFromTable();
	signal headerClicked(string headerId);
	signal headerRightMouseClicked(string headerId, int mouseX, int mouseY);
	signal textFilterChanged(string id, int index, string text);
	signal filterClicked();
	signal saveWidth();
	signal sortingChanged(string headerId, string sortOrder);

	signal widthRecalc();

	signal heightRecalc();

	signal tableViewParamsAccepted();

	signal modelRefresh(int rowIndex, string modelRole);

	Component.onCompleted: {
		tableContainer.headerMinHeight = tableContainer.headerHeight;
		tableContainer.setWidth();

		tableContainer.compl = true;
	}

	// The table is one Tab stop: the arrow keys move the selection inside it, Enter opens the selected row
	// With cell selection the list is the Tab stop: it has the cursor of the cells
	activeFocusOnTab: tableContainer.selectable && !tableContainer.cellSelectionEnabled;

	onActiveFocusChanged: {
		if (tableContainer.activeFocus && tableContainer.cellSelectionEnabled){
			elementsListObj.forceActiveFocus();
		}
	}

	Keys.onPressed: {
		if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter){
			let row = elementsListObj.itemAtIndex(tableContainer.selectionManager.focusedIndex);

			// Not an Enter that finished the editing of a cell
			if (row && (tableContainer.activeFocus || row.activeFocus || Window.activeFocusItem === elementsListObj)){
				row.doubleClicked(0, 0);
				event.accepted = true;
			}

			return;
		}

		if (tableContainer.selectable){
			keySelectionManager.onKeysEvent(event);
		}
	}

	TableSelectionManager {
		id: keySelectionManager;
		table: tableContainer;
	}

	FocusRing {
		z: 1;
		radius: tableContainer.radius;
		active: tableContainer.activeFocus || (tableContainer.cellSelectionEnabled && elementsListObj.activeFocus);
	}

	onTableDecoratorChanged: {
		setDecorators();
	}

	onWidthChanged: {
		if (!visible){
			return;
		}

		tableContainer.setWidth();
		if(tableContainer.wrapMode !== Text.NoWrap){
			pauseHeight.stop();
			pauseHeight.start();
		}
	}

	onHeadersChanged: {
		if(!tableContainer.headers){
			return
		}
		// A column of times gets the date delegate unless the view set its own
		for (let i = 0; i < tableContainer.headers.getItemsCount(); i++){
			let headerId = getHeaderId(i)
			if (!tableContainer.columnContentComps[headerId]){
				tableContainer.columnContentComps[headerId] = getHeaderValueType(i) === "DateTime" ? dateTimeCellComp : null;
			}
		}

		if (defaultHeadersModel == null && headers){
			if (headers.getItemsCount() > 0){
				defaultHeadersModel = headers.copyMe();
			}
		}

		tableContainer.cellSelectionManager.clear();
		tableContainer.setWidth();
	}

	onElementsChanged: {
		// Clear selection and notify rows. Without checkedItemsChanged the row CheckBox keeps
		// a stale checkedState while _checkedItems is already empty (breaks undo/redo restore).
		properties._checkedItems = []
		properties.checkedItemsChanged()

		tableContainer.cellSelectionManager.onRowsReplaced();
		tableContainer.setWidth();
	}

	onWidthRecalc: {
		if (tableContainer.cellSelectionManager.active){
			tableContainer.cellSelectionManager.updateGeometry();
		}
	}
	
	onVisibleChanged: {
		if (visible){
			tableContainer.setWidth();
		}
	}

	onSelectionChanged: {
		if (selection.length > 0 && selectionManager.focusedIndex >= 0){
			elementsListObj.positionViewAtIndex(selectionManager.focusedIndex, ListView.Contain)

			// A table in its full height is scrolled by the page around it
			let row = elementsListObj.itemAtIndex(selectionManager.focusedIndex)
			if (row && tableContainer.activeFocus){
				Functions.showInView(row, 0)
			}
		}
	}

	onContentWidthChanged: {
		if(tableContainer.isFlickable){
			elementsListObj.contentWidth = contentWidth;
		}
	}

	// Sets the default sorting of the view, clearSortingInfo returns to it
	function setSortingInfo(headerId, sortOrder){
		defaultHeaderId = headerId
		defaultSortOrder = sortOrder
		changeSortingInfo(headerId, sortOrder)
	}

	function changeSortingInfo(headerId, sortOrder){
		currentHeaderId = headerId
		currentSortOrder = sortOrder
		sortingChanged(currentHeaderId, currentSortOrder)
	}

	function clearSortingInfo(beQuiet){
		currentHeaderId = defaultHeaderId
		currentSortOrder = defaultSortOrder

		if (!beQuiet){
			sortingChanged(currentHeaderId, currentSortOrder)
		}
	}

	function setDecorators(){
		if (!tableContainer.tableDecorator){
			return;
		}

		if (!tableContainer.headers){
			return;
		}

		tableContainer.headerDecorator = tableContainer.tableDecorator.getTreeItemModel("Headers");
		tableContainer.cellDecorator = tableContainer.tableDecorator.getTreeItemModel("Cells");
		tableContainer.widthDecorator = tableContainer.tableDecorator.getTreeItemModel("CellWidth");

		if (tableContainer.cellDecorator){
			tableContainer.emptyDecorCell = !tableContainer.cellDecorator.getItemsCount()
		}

		tableContainer.emptyDecor = !tableContainer.tableDecorator.getItemsCount();

		if (tableContainer.headerDecorator){
			tableContainer.emptyDecorHeader = !tableContainer.headerDecorator.getItemsCount();
		}

		tableContainer.setBorderParams();

		tableContainer.setWidth();

		if(tableContainer.wrapMode !== Text.NoWrap){
			for(var i = 0; i < tableContainer.headers.getItemsCount(); i++){
				heightModel.append({"cellHeight": 0});
			}
			tableContainer.heightRecalc();
			pauseHeight.stop();
			pauseHeight.start();
		}
	}

	function getSelectedIndexes(){
		return selectionManager.selectedIndexes
	}

	function select(index){
		selectionManager.singleSelect(index)
	}

	function resetSelection(beQuiet){
		selectionManager.clear(beQuiet)
	}

	function checkItem(index){
		if (!tableContainer.checkable){
			return;
		}

		if (tableContainer.isMultiCheckable){
			tableContainer.properties.addCheckedItem(index);
		}
		else{
			tableContainer.properties.addSingleCheckedItem(index);
		}
	}

	function uncheckItem(index){
		if (!tableContainer.checkable){
			return;
		}

		tableContainer.properties.removeCheckedItem(index);
	}

	function itemIsChecked(index){
		return tableContainer.properties.itemIsChecked(index);
	}

	function uncheckAll(){
		if (!tableContainer.checkable){
			return;
		}

		tableContainer.properties.clearCheckedItems();
	}

	function checkAll(){
		if (!tableContainer.checkable || !tableContainer.isMultiCheckable){
			return;
		}

		let indexes = []
		for (let i = 0; i < elementsList.count; i++){
			indexes.push(i);
		}

		tableContainer.properties.addCheckedItems(indexes);
	}

	function isAllChecked(){
		if (!tableContainer.checkable){
			return false;
		}

		for (let i = 0; i < elementsList.count; i++){
			let isChecked = tableContainer.itemIsChecked(i);
			if (!isChecked){
				return false;
			}
		}

		return true;
	}

	function getCheckedItems(){
		return tableContainer.properties._checkedItems;
	}

	function setIsEnabledItem(index, isEnabled){
		tableContainer.properties.setIsEnabledItem(index, isEnabled);
	}

	function allEnabled(){
		tableContainer.properties.clearDisabledItems();
	}

	function setVisibleItem(index, isVisible){
		tableContainer.properties.setIsVisibleItem(index, isVisible);
	}

	function allVisible(){
		tableContainer.properties.clearInvisibleItems();
	}

	function refreshVisibleRows(){
		let y = elementsListObj.contentY;
		let bottom = y + elementsListObj.height;
		let guard = 0;

		while (y < bottom && guard < elementsListObj.count){
			guard = guard + 1;
			let row = elementsListObj.itemAt(0, y + 1);
			if (!row || row.height <= 0){
				return;
			}

			if (row.reused){
				row.reused();
			}

			let nextY = row.y + row.height;
			if (nextY <= y){
				return;
			}
			y = nextY;
		}
	}

	// The share of the table width (0-100) the column takes; -1 gives the column back to the automatic width.
	// The columns without a share divide what is left between them.
	function setColumnWidthPercent(headerId, percent){
		setWidth();
		let index = getHeaderIndex(headerId);
		if (!tableContainer.widthDecorator || index < 0 || index >= tableContainer.widthDecorator.getItemsCount()){
			return;
		}
		tableContainer.widthDecorator.setData("WidthPercent", percent, index);
		setWidth();
	}

	function getHeaderIndex(headerId){
		if (!tableContainer.headers){
			return -1;
		}

		for (let i = 0; i < tableContainer.headers.getItemsCount(); i++){
			if (getHeaderId(i) === headerId){
				return i;
			}
		}

		return -1;
	}

	function getHeaderId(index){
		if (!headers || index < 0 || index >= headers.getItemsCount()){
			return "";
		}

		if (headers.containsKey("id", index)){
			return headers.getData("id", index)
		}

		if (headers.containsKey("m_id", index)){
			return headers.getData("m_id", index)
		}

		return ""
	}

	function getHeaderName(index){
		if (!headers || index < 0 || index >= headers.getItemsCount()){
			return "";
		}

		if (headers.containsKey("name", index)){
			return String(headers.getData("name", index));
		}

		if (headers.containsKey("m_name", index)){
			return String(headers.getData("m_name", index));
		}

		return "";
	}

	// "DateTime": the column holds times in ISO 8601 UTC; empty: text
	function getHeaderValueType(index){
		if (!headers || index < 0 || index >= headers.getItemsCount()){
			return "";
		}

		if (headers.containsKey("valueType", index)){
			return headers.getData("valueType", index)
		}

		if (headers.containsKey("m_valueType", index)){
			return headers.getData("m_valueType", index)
		}

		return ""
	}

	Component {
		id: dateTimeCellComp

		TableCellDateDelegate {}
	}

	function registerFunctionDrawCellDelegate(columnId, func){
		registeredDrawCellFunctions[columnId] = func;
	}

	function setColumnContentComponent(columnIndex, comp){
		if (tableContainer.headers && columnIndex >= 0 && columnIndex < tableContainer.headers.getItemsCount()){
			let headerId = getHeaderId(columnIndex);

			setColumnContentById(headerId, comp);
		}
	}

	function setColumnContentById(headerId, comp){
		tableContainer.columnContentComps[headerId] = comp;
	}

	// The text of a column with its own content, for copying: func(value, rowIndex) returns what the cell shows.
	// Rows out of the view have no cells, so the text cannot be taken from the content.
	function setColumnTextFunction(headerId, func){
		tableContainer.columnTextFunctions[headerId] = func;
	}

	// The text a cell shows, whether its row is in the view or not
	function getCellText(rowIndex, columnIndex){
		let headerId = getHeaderId(columnIndex);
		let model = tableContainer.elements;
		let value = "";
		if (model && model.getData && model.containsKey(headerId, rowIndex)){
			value = model.getData(headerId, rowIndex);
		}
		if (value === undefined || value === null){
			value = "";
		}

		if (tableContainer.columnTextFunctions[headerId]){
			return String(tableContainer.columnTextFunctions[headerId](value, rowIndex));
		}

		if (getHeaderValueType(columnIndex) === "DateTime"){
			return Functions.dateTimeText(value);
		}

		if (typeof value === "object"){
			// A link shows its name; a list has no text
			return value.containsKey && value.containsKey("name") ? String(value.getData("name")) : "";
		}

		return String(value);
	}

	// Puts the picked cells, or the selected rows, on the clipboard; false when there is nothing to copy
	function copyCells(withHeaders){
		let text = tableContainer.cellSelectionManager.getText(withHeaders);
		if (text === ""){
			return false;
		}

		let clipboardProxy = clipboardProxyComp.createObject(tableContainer);
		clipboardProxy.text = text;
		clipboardProxy.selectAll();
		clipboardProxy.copy();
		clipboardProxy.destroy();

		return true;
	}

	// TextInput and not TextEdit: a TextEdit offers HTML too, and a spreadsheet takes it before the plain text
	Component {
		id: clipboardProxyComp

		TextInput {
			visible: false
			maximumLength: 2147483647
		}
	}

	// Shortcuts work in every keyboard layout, the key of an event does not
	Shortcut {
		sequences: [StandardKey.Copy]
		enabled: tableContainer.cellSelectionEnabled && elementsListObj.activeFocus
		onActivated: {
			tableContainer.copyCells(false)
		}
	}

	Shortcut {
		sequences: [StandardKey.SelectAll]
		enabled: tableContainer.cellSelectionEnabled && elementsListObj.activeFocus
		onActivated: {
			tableContainer.cellSelectionManager.selectAll()
		}
	}

	TableSelectionManager {
		id: rowKeysManager
		table: tableContainer
	}

	// The keys of a table with cell selection: the cells first, then the rows
	function handleKey(event){
		tableContainer.cellSelectionManager.onKeysEvent(event);
		if (event.accepted || tableContainer.elementsCount === 0){
			return;
		}

		let isRowSelected = tableContainer.selectionManager.selectedIndexes.length > 0;
		if (event.key === Qt.Key_Home){
			rowKeysManager.moveFocusedIndex(0, event);
			event.accepted = true;
		}
		else if (event.key === Qt.Key_End){
			rowKeysManager.moveFocusedIndex(tableContainer.elementsCount - 1, event);
			event.accepted = true;
		}
		else if (!isRowSelected && (event.key === Qt.Key_Up || event.key === Qt.Key_Down)){
			tableContainer.select(tableContainer.getFirstRowInView());
			event.accepted = true;
		}
		else{
			rowKeysManager.onKeysEvent(event);
			if (event.accepted){
				tableContainer.cellSelectionManager.clear();
			}
		}
	}

	function getPageStep(){
		return rowKeysManager.getPageStep();
	}

	function getFirstRowInView(){
		return Math.max(0, elementsListObj.indexAt(elementsListObj.contentX + 1, elementsListObj.contentY + 1));
	}

	// Scrolls the least needed to show the cursor cell
	function showCursorCell(){
		let cells = tableContainer.cellSelectionManager;
		elementsListObj.positionViewAtIndex(cells.cursorRow, ListView.Contain);

		if (tableContainer.isFlickable){
			let left = elementsListObj.originX + tableContainer.checkColumnWidth + cells.cursorLeft;
			let right = left + cells.cursorWidth;
			if (left < elementsListObj.contentX){
				elementsListObj.contentX = left;
			}
			else if (right > elementsListObj.contentX + elementsListObj.width){
				elementsListObj.contentX = right - elementsListObj.width;
			}
		}
	}

	// The context menu by the keyboard, at the cursor cell or at the current row; its commands work on that row
	function openContextMenu(){
		let isCells = tableContainer.cellSelectionManager.active;
		let rowIndex = isCells ? tableContainer.cellSelectionManager.cursorRow : tableContainer.selectionManager.focusedIndex;
		if (rowIndex < 0 || rowIndex >= tableContainer.elementsCount){
			return false;
		}

		elementsListObj.positionViewAtIndex(rowIndex, ListView.Contain);
		let row = elementsListObj.itemAtIndex(rowIndex);
		if (!row){
			return false;
		}

		if (!tableContainer.selectionManager.isSelected(rowIndex)){
			tableContainer.select(rowIndex);
		}

		let x = tableContainer.checkColumnWidth + (isCells ? tableContainer.cellSelectionManager.cursorLeft : 0) + Style.marginM;
		let point = row.mapToItem(null, x, row.height);
		tableContainer.rightButtonMouseClicked(point.x, point.y);

		return true;
	}

	// The width of a column as its cells take it, 0 for a hidden one
	function getColumnWidth(index){
		if (tableContainer.widthDecoratorDynamic.isValidData("Width", index)){
			let width = tableContainer.widthDecoratorDynamic.getData("Width", index);
			if (width >= 0){
				return width;
			}
		}

		if (tableContainer.isFlickable){
			return tableContainer.defaultColumnWidth;
		}

		return tableContainer.columnCount > 0 ? elementsListObj.width / tableContainer.columnCount : 0;
	}

	function updateFirstVisibleColumnIndex(){
		for (let i = 0; i < tableContainer.widthDecoratorDynamic.getItemsCount(); i++){
			if (tableContainer.widthDecoratorDynamic.getData("Width", i) > 0){
				tableContainer.firstVisibleColumnIndex = i;

				return;
			}
		}

		tableContainer.firstVisibleColumnIndex = 0;
	}

	// The look of a header cell, from the header decorator; the cell of the checkbox column uses the one of the first cell.
	function headerCellColor(index){
		if (tableContainer.emptyDecorHeader || !tableContainer.headerDecorator.isValidData("Color", index)){
			return "transparent";
		}

		return tableContainer.headerDecorator.getData("Color", index);
	}

	function headerCellOpacity(index){
		if (tableContainer.emptyDecorHeader || !tableContainer.headerDecorator.isValidData("Opacity", index)){
			return 1;
		}

		return tableContainer.headerDecorator.getData("Opacity", index);
	}

	function headerCellRadius(index){
		if (tableContainer.emptyDecorHeader || !tableContainer.headerDecorator.isValidData("CellRadius", index)){
			return 0;
		}

		return tableContainer.headerDecorator.getData("CellRadius", index);
	}

	// Whether the corner of a header cell is rounded; the corner is "LeftTopRound", "RightTopRound", "LeftBottomRound" or "RightBottomRound".
	function isHeaderCornerRounded(corner, index){
		if (tableContainer.emptyDecorHeader || !tableContainer.headerDecorator.isValidData(corner, index)){
			return false;
		}

		return tableContainer.headerDecorator.getData(corner, index);
	}

	function setCellHeight(){
		var maxVal = 0;
		for(var i = 0; i < heightModel.count; i++){
			var currVal = heightModel.get(i).cellHeight;
			if(currVal > maxVal){
				maxVal = currVal;
			}
		}
		tableContainer.headerHeight = Math.max(maxVal, tableContainer.headerMinHeight);
	}

	function setWidth(){
		if (!tableContainer.widthDecorator || !tableContainer.headers || !tableContainer.widthDecoratorDynamic){
			return;
		}
		let totalWidth = 0;

		let headersCount = tableContainer.headers.getItemsCount();
		let tableWidth_ = elementsListObj.width;
		//        var tableWidth_ = Math.max(tableContainer.width, tableContainer.contentWidth)

		if(tableContainer.widthDecorator.getItemsCount() === 0 && headersCount !== 0){
			for(let ind = 0; ind < headersCount ; ind++){
				let index = tableContainer.widthDecorator.insertNewItem();
				tableContainer.widthDecorator.setData("Width",-1,index);
				tableContainer.widthDecorator.setData("WidthPercent",-1,index);
			}
		}

		// Called on every width, header, element and visibility change; widths that come out the same
		// are not recomputed, or every cell and header would be resized again for nothing.
		let widthSignature = tableWidth_ + "|" + tableContainer.isFlickable + "|" + tableContainer.minCellWidth + "|" + tableContainer.defaultColumnWidth + "|" + headersCount;
		for (let k = 0; k < tableContainer.widthDecorator.getItemsCount(); k++){
			widthSignature += "|" + getHeaderId(k) + ":" + tableContainer.widthDecorator.getData("Width", k) + ":" + tableContainer.widthDecorator.getData("WidthPercent", k);
		}

		if (widthSignature === tableContainer.lastWidthSignature && tableContainer.widthDecoratorDynamic.getItemsCount() > 0){
			return;
		}

		tableContainer.lastWidthSignature = widthSignature;

		tableContainer.widthDecoratorDynamic.clear();
		tableContainer.widthDecoratorDynamic.copy(tableContainer.widthDecorator);

		let count_ = 0; // Count column with auto width
		let visibleColumnCount = 0;
		let lengthMinus = 0; // Total column width without automatic width

		for(let i = 0; i < tableContainer.widthDecorator.getItemsCount(); i++){
			var width_ = tableContainer.widthDecorator.isValidData("Width",i) ? tableContainer.widthDecorator.getData("Width",i): -1;
			var widthPercent_ = tableContainer.widthDecorator.isValidData("WidthPercent",i) ? tableContainer.widthDecorator.getData("WidthPercent",i): -1;

			if (width_ !== 0 && widthPercent_ !== 0){
				visibleColumnCount++;
			}

			if((width_ === -1) && (widthPercent_ === -1)){
				count_++;
			}
			else{
				width_ = width_< 0 ? 0 : width_;
				let newWidth;
				if(widthPercent_ >= 0){
					newWidth = tableWidth_ * (widthPercent_ / 100);
				}
				else {
					newWidth = width_;
				}
				lengthMinus += newWidth;

			}
		}

		if((tableWidth_ /*- lengthMinus*/) < visibleColumnCount * tableContainer.minCellWidth || count_ == tableContainer.widthDecorator.getItemsCount()){
			tableContainer.widthDecoratorDynamic.clear();
			for(let ind = 0; ind < headersCount; ind++){
				let index = tableContainer.widthDecoratorDynamic.insertNewItem();

				let columnWidth = tableContainer.widthDecorator.getData("Width", ind);
				if (columnWidth === 0){
					tableContainer.widthDecoratorDynamic.setData("Width", 0, index);
				}
				else{
					let defWidth = tableContainer.isFlickable ? tableContainer.defaultColumnWidth : tableWidth_/visibleColumnCount;
					tableContainer.widthDecoratorDynamic.setData("Width", defWidth, index);
					totalWidth += defWidth;
				}
			}
		}
		else {
			for(let i = 0; i < tableContainer.widthDecorator.getItemsCount(); i++){
				let width_ = tableContainer.widthDecorator.isValidData("Width",i) ? tableContainer.widthDecorator.getData("Width",i): -1;
				let widthPercent_ = tableContainer.widthDecorator.isValidData("WidthPercent",i) ? tableContainer.widthDecorator.getData("WidthPercent",i): -1;

				if (widthPercent_ >= 0 || width_ < 0  && widthPercent_ >= 0){
					tableContainer.widthDecoratorDynamic.setData("Width", widthPercent_*tableWidth_/100,i);
				}
				else if(width_ < 0  && widthPercent_ < 0 ){
					let defWidth = tableContainer.isFlickable ? tableContainer.defaultColumnWidth : (tableWidth_ - lengthMinus)/count_;
					tableContainer.widthDecoratorDynamic.setData("Width",defWidth,i);
				}
				else if(width_ >= 0  && widthPercent_ < 0 || width_ >= 0  && widthPercent_ >= 0){
					tableContainer.widthDecoratorDynamic.setData("Width", width_,i);
				}
				totalWidth += tableContainer.widthDecoratorDynamic.getData("Width", i);

			}
		}
		if(tableContainer.isFlickable){
			tableContainer.contentWidth = totalWidth;
		}
		tableContainer.updateFirstVisibleColumnIndex();
		tableContainer.widthRecalc();
	}

	function setBorderParams(){
		if(tableContainer.emptyDecorHeader){
			return;
		}
		if(!tableContainer.canSetBorderParams){
			return;
		}

		if(tableContainer.headerDecorator.isValidData("BorderColorHorizontal")){
			tableContainer.borderColorHorizontal = tableContainer.headerDecorator.getData("BorderColorHorizontal");
		}
		if(tableContainer.headerDecorator.isValidData("BorderColorVertical")){
			tableContainer.borderColorVertical = tableContainer.headerDecorator.getData("BorderColorVertical");
		}
		if(tableContainer.headerDecorator.isValidData("HorizontalBorderSize")){
			tableContainer.horizontalBorderSize = tableContainer.headerDecorator.getData("HorizontalBorderSize");
		}
		if(tableContainer.headerDecorator.isValidData("VerticalBorderSize")){
			tableContainer.verticalBorderSize = tableContainer.headerDecorator.getData("VerticalBorderSize");
		}
		if(tableContainer.headerDecorator.isValidData("VisibleLeftBorderFirst")){
			tableContainer.visibleLeftBorderFirst = tableContainer.headerDecorator.getData("VisibleLeftBorderFirst");
		}
		if(tableContainer.headerDecorator.isValidData("VisibleRightBorderLast")){
			tableContainer.visibleRightBorderLast = tableContainer.headerDecorator.getData("VisibleRightBorderLast");
		}
		if(tableContainer.headerDecorator.isValidData("VisibleTopBorderFirst")){
			tableContainer.visibleTopBorderFirst = tableContainer.headerDecorator.getData("VisibleTopBorderFirst");
		}
		if(tableContainer.headerDecorator.isValidData("VisibleBottomBorderLast")){
			tableContainer.visibleBottomBorderLast = tableContainer.headerDecorator.getData("VisibleBottomBorderLast");
		}
		if(tableContainer.headerDecorator.isValidData("WrapMode")){
			tableContainer.wrapMode = tableContainer.headerDecorator.getData("WrapMode");
		}
		if(tableContainer.headerDecorator.isValidData("IsRightBorder")){
			tableContainer.isRightBorder = tableContainer.headerDecorator.getData("IsRightBorder");
		}
		if(tableContainer.headerDecorator.isValidData("ElideMode")){
			tableContainer.elideMode = tableContainer.headerDecorator.getData("ElideMode");
		}
	}

	function setContentHeight(content_height){
		elementsBg.contentHeight = content_height;
	}
	function getContentHeight(){
		return elementsBg.contentHeight;
	}


	// Rows in the viewport fill their cells at once. The others fill within a time slice per tick and the rest
	// wait in one queue, top row first, so a page of rows paints progressively instead of freezing.
	property string lastWidthSignature: "";
	property real rowFillSliceStart: 0;
	property int rowFillSliceMs: 40;
	property var pendingFillRows: [];

	function rowFillIndex(rowViewer){
		return rowViewer.rowDelegate && rowViewer.rowDelegate.rowIndex !== undefined ? rowViewer.rowDelegate.rowIndex : -1;
	}

	// From the row index rather than the row's position: a row being built is not positioned yet.
	function rowIsInViewport(rowViewer){
		let rowIndex = tableContainer.rowFillIndex(rowViewer);
		if (rowIndex < 0 || tableContainer.itemHeight <= 0){
			return false;
		}

		let rowTop = rowIndex * tableContainer.itemHeight;
		let viewTop = elementsListObj.contentY - elementsListObj.originY;

		return rowTop + tableContainer.itemHeight > viewTop && rowTop < viewTop + elementsListObj.height;
	}

	function rowFillSliceLeft(){
		let now = Date.now();
		if (tableContainer.rowFillSliceStart === 0){
			tableContainer.rowFillSliceStart = now;
			rowFillSliceTimer.restart();

			return true;
		}

		return now - tableContainer.rowFillSliceStart < tableContainer.rowFillSliceMs;
	}

	// False queues the row: the table fills it later through fillRowCells().
	function takeRowFillSlice(rowViewer){
		if (tableContainer.rowIsInViewport(rowViewer) || tableContainer.rowFillSliceLeft()){
			return true;
		}

		let queue = tableContainer.pendingFillRows;
		if (queue.indexOf(rowViewer) < 0){
			let rowIndex = tableContainer.rowFillIndex(rowViewer);
			let position = queue.length;
			while (position > 0 && tableContainer.rowFillIndex(queue[position - 1]) > rowIndex){
				position--;
			}

			queue.splice(position, 0, rowViewer);
		}

		if (!rowFillQueueTimer.running){
			rowFillQueueTimer.start();
		}

		return false;
	}

	function cancelRowFill(rowViewer){
		let index = tableContainer.pendingFillRows.indexOf(rowViewer);
		if (index >= 0){
			tableContainer.pendingFillRows.splice(index, 1);
		}
	}

	// Always fills the first row, so a slice too short for any row still makes progress.
	function fillPendingRows(){
		let queue = tableContainer.pendingFillRows;
		tableContainer.pendingFillRows = [];

		let start = Date.now();
		for (let i = 0; i < queue.length; i++){
			if (i > 0 && Date.now() - start >= tableContainer.rowFillSliceMs && !tableContainer.rowIsInViewport(queue[i])){
				tableContainer.pendingFillRows.push(queue[i]);
				continue;
			}

			queue[i].fillRowCells();
		}

		if (tableContainer.pendingFillRows.length === 0){
			rowFillQueueTimer.stop();
		}
	}

	Timer {
		id: rowFillSliceTimer;
		interval: 0;
		onTriggered: {
			tableContainer.rowFillSliceStart = 0;
		}
	}

	// One timer for the table instead of one per waiting row. Not 0: Qt never fires a repeating Timer with a zero interval.
	Timer {
		id: rowFillQueueTimer;
		interval: 1;
		repeat: true;
		onTriggered: {
			tableContainer.fillPendingRows();
		}
	}

	Timer {
		id: listWidthTimer;
		interval: 0;
		onTriggered: {
			if (tableContainer.visible){
				tableContainer.setWidth();
			}
		}
	}

	PauseAnimation {
		id: pauseWidth;
		duration: 100;
		onFinished: {
			tableContainer.setWidth();
		}
	}

	PauseAnimation {
		id: pauseHeight;
		duration: 100;
		onFinished: {
			tableContainer.setCellHeight();
		}
	}

	ListModel{
		id: heightModel;
	}

	Rectangle {
		id: headersPanel;
		objectName: "TableHeaders"

		anchors.left: parent.left;
		anchors.right: parent.right;
		anchors.top: parent.top;

		height: visible ? tableContainer.headerHeight: 0;

		visible: headersList.count > 0 && tableContainer.showHeaders;

		color: Style.baseColor;

		clip: true;

		// The header cell of the checkbox column, built like the first header cell it sits next to:
		// the borders outside, the decorated background between them.
		Item {
			id: checkBoxHeaderCell;

			anchors.left: parent.left;
			anchors.top: parent.top;
			anchors.bottom: parent.bottom;

			width: tableContainer.checkColumnWidth;

			visible: tableContainer.checkable;

			Rectangle {
				id: checkBoxHeaderTopBorder;

				anchors.left: parent.left;
				anchors.right: parent.right;
				anchors.top: parent.top;

				height: tableContainer.visibleTopBorderFirst ? tableContainer.horizontalBorderSize : 0;
				color: tableContainer.borderColorHorizontal;
			}

			Rectangle {
				id: checkBoxHeaderBottomBorder;

				anchors.left: parent.left;
				anchors.right: parent.right;
				anchors.bottom: parent.bottom;

				height: tableContainer.visibleBottomBorderLast ? tableContainer.horizontalBorderSize : 0;
				color: tableContainer.borderColorHorizontal;
			}

			Rectangle {
				id: checkBoxHeaderBackground;

				anchors.left: parent.left;
				anchors.right: parent.right;
				anchors.top: checkBoxHeaderTopBorder.bottom;
				anchors.bottom: checkBoxHeaderBottomBorder.top;

				color: tableContainer.headerCellColor(tableContainer.firstVisibleColumnIndex);
				opacity: tableContainer.headerCellOpacity(tableContainer.firstVisibleColumnIndex);
				radius: tableContainer.headerCellRadius(tableContainer.firstVisibleColumnIndex);

				// The side next to the first header cell is never rounded.
				Rectangle {
					anchors.right: parent.right;
					anchors.top: parent.top;
					anchors.bottom: parent.bottom;

					width: parent.width / 2;
					color: parent.color;
				}

				Rectangle {
					anchors.left: parent.left;
					anchors.top: parent.top;

					width: parent.width / 2;
					height: parent.height / 2;
					color: parent.color;
					visible: !tableContainer.isHeaderCornerRounded("LeftTopRound", tableContainer.firstVisibleColumnIndex);
				}

				Rectangle {
					anchors.left: parent.left;
					anchors.bottom: parent.bottom;

					width: parent.width / 2;
					height: parent.height / 2;
					color: parent.color;
					visible: !tableContainer.isHeaderCornerRounded("LeftBottomRound", tableContainer.firstVisibleColumnIndex);
				}
			}
		}

		CheckBox {
			id: checkBox;

			z: 1000;

			anchors.verticalCenter: parent.verticalCenter;
			anchors.left: parent.left;
			anchors.leftMargin: Style.marginM;

			visible: tableContainer.checkable && tableContainer.elementsList.count > 0 && tableContainer.canSelectAll;

			isActive: !tableContainer.readOnly;
			
			property bool isAllItemChecked: tableContainer.isAllItemChecked;
			
			onIsAllItemCheckedChanged: {
				checkState = isAllItemChecked ? Qt.Checked : Qt.Unchecked;
			}

			function nextCheckState(){
				if (tableContainer.readOnly){
					return;
				}
				if (checkBox.checkState === Qt.Unchecked){
					checkState = Qt.Checked;
					tableContainer.checkAll();
				}
				else{
					checkState = Qt.Unchecked;
					tableContainer.uncheckAll();
				}
			}
		}

		ListView {
			id: headersList;

			anchors.left: tableContainer.checkable ? checkBoxHeaderCell.right : parent.left;
			anchors.right: parent.right;
			anchors.top: parent.top;
			anchors.bottom: parent.bottom;

			clip: true;
			reuseItems: true
			orientation: ListView.Horizontal;
			spacing: 0;
			model: tableContainer.headers;
			boundsBehavior: Flickable.StopAtBounds;
			contentX: tableContainer.elementsList.contentX;
			contentWidth: tableContainer.elementsList.contentWidth;
			interactive: false;
			cacheBuffer: Math.max(tableContainer.elementsList.contentWidth, tableContainer.width, 0);
			property bool compl: false;

			currentIndex: 0;

			Component.onCompleted: {
				headersList.compl = true;
			}
			onContentXChanged: {
				if(tableContainer.isFlickable){
					elementsListObj.contentX = headersList.contentX + elementsListObj.originX
				}
			}
			
			onModelChanged: {
				if (model){
					tableContainer.columnCount = model.getItemsCount();
				}
				else{
					tableContainer.columnCount = 0;
				}
			}

		}//Headers ListView

		Rectangle{
			id: bottomLine;

			anchors.left: parent.left;
			anchors.right: parent.right;
			anchors.bottom: parent.bottom;

			height: 1;
			z: 2;

			// Separates the column titles from the rows, as the header of a VS Code table does.
			color: Style.borderColor;
			visible: true;
		}
	}//headers

	Rectangle {
		id: elementsBg;

		anchors.fill: elementsListObj;
		color: tableContainer.color;//Style.baseColor;

		radius: tableContainer.radius;

		property real contentY: elementsListObj.contentY;
		property real originY: 0;
		property real contentWidth: elementsListObj.contentWidth;
		property real contentHeight: height;
	}

	property int scrollbarRightMargin: 0;

	CustomScrollbar {
		id: scrollbar;

		z: 100;

		anchors.right: parent.right;
		anchors.rightMargin: tableContainer.scrollbarRightMargin;
		anchors.bottom: elementsListObj.bottom;
		anchors.top: elementsListObj.top;

		secondSize: Style.marginM;
		targetItem: tableContainer.isFrameScrolling ? elementsBg : elementsListObj;

		onContentYSignal:{
			if(tableContainer.isFrameScrolling){
				elementsListObj.contentY = contentY;
			}
		}
	}

	CustomScrollbar{
		id: scrollHoriz;

		z: 101;

		anchors.right: elementsListObj.right;
		anchors.top: elementsListObj.bottom;
		anchors.topMargin: 1;

		secondSize: Style.marginM;
		allowableGapHor: 3;
		vertical: false;
		targetItem: elementsListObj;
	}

	ListView {
		id: elementsListObj;

		anchors.left: parent.left;
		anchors.right: scrollbar.visible ? scrollbar.left : parent.right;
		anchors.top: headersPanel.bottom;
		anchors.topMargin: tableContainer.headerGap;
		anchors.bottom: parent.bottom;
		anchors.bottomMargin: scrollHoriz.visible ? scrollHoriz.secondSize + scrollHoriz.anchors.topMargin : 0;

		boundsBehavior: Flickable.StopAtBounds;
		reuseItems: true

		// cacheBuffer: elementsListObj.count * tableContainer.itemHeight;

		clip: true;

		property bool scrollVisible: scrollbar.visible;
		onScrollVisibleChanged: {
			if(tableContainer.isFlickable){
				tableContainer.setWidth();
			}
		}

		onContentXChanged: {
			if(tableContainer.isFlickable){
				headersList.contentX = elementsListObj.contentX + headersList.originX
			}
		}

		onContentWidthChanged: {
			if(tableContainer.isFlickable){
				tableContainer.contentWidth = contentWidth;
			}
		}

		// Columns are sized from this list's width, which also changes without the table's (the vertical
		// scrollbar showing or hiding, anchors settling after the table resized). Rows sized to a stale width
		// left a horizontal scrollbar that never went away. On the next tick: resizing the columns inside this
		// change shows or hides the scrollbars, which change this width again - a binding loop.
		onWidthChanged: {
			listWidthTimer.restart();
		}

		onContentYChanged: {
			if(tableContainer.isFrameScrolling){
				elementsBg.contentY = elementsListObj.contentY;
			}
		}

		activeFocusOnTab: tableContainer.cellSelectionEnabled;

		// The row with the focus takes the keys first; the list has them when it got the focus itself or when
		// that row went out of the view.
		Keys.onPressed: {
			if (tableContainer.cellSelectionEnabled){
				tableContainer.handleKey(event);
			}
		}

		// On the list and not on the rows: the row under the press goes to the pool when the list scrolls.
		// Only the mouse: a finger scrolls the rows.
		DragHandler {
			id: cellDragHandler;

			target: null;
			enabled: tableContainer.cellSelectionEnabled;
			acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad;
			// Before the list takes the drag to scroll
			dragThreshold: Qt.styleHints.startDragDistance / 2;
			grabPermissions: PointerHandler.CanTakeOverFromAnything;

			onActiveChanged: {
				if (cellDragHandler.active){
					cellDrag.start(cellDragHandler.centroid.scenePressPosition, (cellDragHandler.centroid.modifiers & Qt.ControlModifier) !== 0);
					cellDrag.move(cellDragHandler.centroid.scenePosition);
				}
				else{
					cellDrag.stop();
				}
			}

			onCentroidChanged: {
				if (cellDragHandler.active){
					cellDrag.move(cellDragHandler.centroid.scenePosition);
				}
			}
		}
	}//Elements ListView

	// Picks cells while the mouse is dragged and scrolls the list when the mouse is outside of it.
	QtObject {
		id: cellDrag;

		property bool started: false;
		property real pointerX: 0;
		property real pointerY: 0;

		// isAdded: beside the picked cells, with Ctrl
		function start(scenePoint, isAdded){
			let point = elementsListObj.mapFromItem(null, scenePoint.x, scenePoint.y);
			// Below the last row there is nothing to pick
			if (elementsListObj.count === 0 || point.y + elementsListObj.contentY >= elementsListObj.originY + elementsListObj.contentHeight){
				return;
			}

			let row = cellDrag.rowAt(point.y);
			if (row < 0){
				return;
			}

			cellDrag.started = true;
			elementsListObj.forceActiveFocus();
			tableContainer.cellSelectionManager.startArea(row, cellDrag.columnAt(point.x), isAdded);
		}

		function move(scenePoint){
			if (!cellDrag.started){
				return;
			}

			let point = elementsListObj.mapFromItem(null, scenePoint.x, scenePoint.y);
			cellDrag.pointerX = point.x;
			cellDrag.pointerY = point.y;
			cellDrag.extend();

			if (cellDrag.scrollStep(point.y, elementsListObj.height) !== 0 || cellDrag.scrollStep(point.x, elementsListObj.width) !== 0){
				cellDragScrollTimer.start();
			}
			else{
				cellDragScrollTimer.stop();
			}
		}

		function stop(){
			cellDrag.started = false;
			cellDragScrollTimer.stop();
		}

		function extend(){
			let row = cellDrag.rowAt(cellDrag.pointerY);
			if (row >= 0){
				tableContainer.cellSelectionManager.extendCells(row, cellDrag.columnAt(cellDrag.pointerX));
			}
		}

		// The row at y of the list, the last one below the rows
		function rowAt(y){
			let contentY = Math.max(0, Math.min(y, elementsListObj.height - 1)) + elementsListObj.contentY;
			if (contentY >= elementsListObj.originY + elementsListObj.contentHeight){
				return elementsListObj.count - 1;
			}

			return elementsListObj.indexAt(elementsListObj.contentX + 1, contentY);
		}

		function columnAt(x){
			let viewX = Math.max(0, Math.min(x, elementsListObj.width - 1));
			return tableContainer.cellSelectionManager.getColumnIdAt(viewX + elementsListObj.contentX - tableContainer.checkColumnWidth);
		}

		// Faster the farther the mouse is from the list
		function scrollStep(position, size){
			if (position < 0){
				return Math.max(position, -tableContainer.itemHeight);
			}

			return position > size ? Math.min(position - size, tableContainer.itemHeight) : 0;
		}

		function scroll(){
			let maxY = elementsListObj.originY + Math.max(0, elementsListObj.contentHeight - elementsListObj.height);
			let nextY = elementsListObj.contentY + cellDrag.scrollStep(cellDrag.pointerY, elementsListObj.height);
			elementsListObj.contentY = Math.max(elementsListObj.originY, Math.min(nextY, maxY));

			if (tableContainer.isFlickable){
				let maxX = elementsListObj.originX + Math.max(0, elementsListObj.contentWidth - elementsListObj.width);
				let nextX = elementsListObj.contentX + cellDrag.scrollStep(cellDrag.pointerX, elementsListObj.width);
				elementsListObj.contentX = Math.max(elementsListObj.originX, Math.min(nextX, maxX));
			}

			cellDrag.extend();
		}
	}

	Timer {
		id: cellDragScrollTimer;

		interval: 40;
		repeat: true;
		onTriggered: {
			cellDrag.scroll();
		}
	}

	function resetViewParams(){
		tableViewParams.clear();

		if (defaultHeadersModel){
			for (let i = 0; i < defaultHeadersModel.getItemsCount(); i++){
				let headerId = defaultHeadersModel.get(i).item.m_id;
				tableViewParams.setHeaderSize(headerId, -1);
				tableViewParams.setHeaderVisible(headerId, !tableContainer.hiddenHeaderIds.includes(headerId));
				tableViewParams.setHeaderOrder(headerId, i)
			}
		}

		updateWidthFromViewParams();
	}

	function updateWidthFromViewParams(){

		if(tableContainer.canSwapColumns){
			let swappedHeaderIndex = []
			for (let i = 0; i < tableContainer.tableViewParams.getItemsCount(); i++){
				let headerViewParamId = tableContainer.tableViewParams.getData("HeaderId", i);
				let index = getHeaderIndex(headerViewParamId);
				if (index >= 0 && i != index && !swappedHeaderIndex.includes(index)){
					tableContainer.widthDecorator.swapItems(i, index);
					tableContainer.headers.swapItems(i, index);
				}
			}
			headersList.model = 0;
			headersList.model = tableContainer.headers;
		}

		tableContainer.cellSelectionManager.clear();

		for (let i = 0; i < tableContainer.widthDecorator.getItemsCount(); i++){
			let headerId = getHeaderId(i)
			for (let j = 0; j < tableContainer.tableViewParams.getItemsCount(); j++){
				let id = tableContainer.tableViewParams.getData("HeaderId", j);
				if (headerId === id){
					let visible = tableContainer.tableViewParams.getData("Visible", j);
					let size = tableContainer.tableViewParams.getData("Size", j);

					if (visible){
						tableContainer.widthDecorator.setData("WidthPercent", size, i)
						tableContainer.widthDecorator.setData("Width", size, i)
					}
					else{
						tableContainer.widthDecorator.setData("WidthPercent", 0, i)
						tableContainer.widthDecorator.setData("Width", 0, i)
					}

					break;

				}
			}
		}

		tableContainer.setWidth();

	}

	function fitToWidth(){
		if (!tableContainer.isFlickable ||!tableContainer.widthDecorator || !tableContainer.headers || !tableContainer.widthDecoratorDynamic){
			return;
		}

		let rowNumberColumnWidth = 0;
		let rowNumberColumnPercent = 0
		let restPercent = 0;
		let isVisibleRowNumberColumn = false;

		let headersCount = tableContainer.headers.getItemsCount();
		let tableWidth_ = elementsListObj.width;

		let visibleColumnCount = 0;

		for(let i = 0; i < tableContainer.widthDecoratorDynamic.getItemsCount(); i++){
			let width_ = tableContainer.widthDecoratorDynamic.isValidData("Width",i) ? tableContainer.widthDecoratorDynamic.getData("Width",i): -1;
			if (width_ !== 0){
				visibleColumnCount++;
				let headerId__ = getHeaderId(i)
				if(headerId__ == "n"){
					rowNumberColumnWidth = width_;
				}
			}
		}

		for(let ind = 0; ind < headersCount; ind++){

			let columnWidth = tableContainer.widthDecoratorDynamic.getData("Width", ind);

			if(columnWidth <= 0){
				tableContainer.widthDecoratorDynamic.setData("Width", 0, ind);
				tableContainer.widthDecorator.setData("Width", 0, ind);
				tableContainer.widthDecorator.setData("WidthPercent", 0, ind);
			}
			else {
				isVisibleRowNumberColumn = rowNumberColumnWidth > 0;

				let isGeneralWidthForNumberColumn = !isVisibleRowNumberColumn ? true : (tableWidth_ - rowNumberColumnWidth)/(visibleColumnCount-1) < rowNumberColumnWidth

				let defWidth = isGeneralWidthForNumberColumn ? tableWidth_/visibleColumnCount :
															   (tableWidth_ - rowNumberColumnWidth)/(visibleColumnCount -1);

				let percent = (defWidth/tableWidth_) * 100;

				let headerId = getHeaderId(ind)

				if(headerId == "n"){
					if(isVisibleRowNumberColumn){
						rowNumberColumnWidth  = isGeneralWidthForNumberColumn ? tableWidth_/visibleColumnCount : rowNumberColumnWidth;
						rowNumberColumnPercent = (rowNumberColumnWidth/tableWidth_) * 100;
						tableContainer.widthDecoratorDynamic.setData("Width", rowNumberColumnWidth, ind);
						tableContainer.widthDecorator.setData("Width", rowNumberColumnWidth, ind);
						tableContainer.widthDecorator.setData("WidthPercent", rowNumberColumnPercent, ind);

						tableViewParams.setHeaderSize(headerId, rowNumberColumnPercent)
					}
				}
				else {
					tableContainer.widthDecoratorDynamic.setData("Width", defWidth, ind);
					tableContainer.widthDecorator.setData("Width", defWidth, ind);
					tableContainer.widthDecorator.setData("WidthPercent", percent, ind);

					tableViewParams.setHeaderSize(headerId, percent)

					restPercent += percent;
				}

			}

		}//for

		tableContainer.saveWidth();

		tableContainer.contentWidth = tableWidth_;

		tableContainer.updateFirstVisibleColumnIndex();
		tableContainer.widthRecalc();

	}

	function fitToWidthOptional(){
		if(tableContainer.isFlickable){
			if(tableContainer.contentWidth < elementsListObj.width){
				fitToWidth();
			}
		}
	}
}


