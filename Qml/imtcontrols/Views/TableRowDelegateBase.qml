import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0

Rectangle {
	id: tableDelegateContainer;

	// Test instrumentation: makes every collection row addressable by index for GUI tests
	// (Tests/ProLifeGui). Inert - objectName has no runtime/visual effect.
	objectName: "TableRow_" + rowIndex;

	width: Style.sizeHintXXXL;
	height: minHeight;
	property real minHeight: Style.controlHeightL;
	property real contentHeight: height;

	// Row chrome is painted by backgroundRect with solid colors (no opacity
	// overlays). Root stays transparent so child cell content is never faded.
	color: "transparent";

	visible: true

	property int textTopMargin: Style.marginS;
	property int columnCount: tableItem ? tableItem.columnCount : 0;

	property bool selected: false;
	property int checkedState: Qt.Unchecked;

	property TableBase tableItem: null;

	property var dataModel: model;

	property int rowIndex: model.index;

	property TreeItemModel cellDecorator : tableItem.cellDecorator

	property alias mouseArea: ma;

	property bool readOnly: false;

	property bool enabled: true;

	// Kept for API compatibility with older call sites / themes; painting no
	// longer multiplies background color by these values.
	property real selectedOpacity: ((Style.selectedOpacity !== undefined && Style.selectedOpacity !== null) ?  Style.selectedOpacity :  0.5);
	property real hoverOpacity:((Style.hoverOpacity !== undefined && Style.hoverOpacity !== null) ?  Style.hoverOpacity :  selectedOpacity/2);

	//
	property string borderColorHorizontal: "transparent";
	property string borderColorVertical: "transparent";
	property int horizontalBorderSize: 0;
	property int verticalBorderSize: 0;

	property bool visibleLeftBorderFirst: true;
	property bool visibleRightBorderLast: false;
	property bool visibleTopBorderFirst: false;
	property bool visibleBottomBorderLast: true;

	property bool canSetBorderParams: tableItem ? tableItem.canSetBorderParams : false;
	property int wrapMode: tableItem ? tableItem.wrapMode_deleg : Text.NoWrap;
	property int elideMode: Text.ElideRight;
	property bool isRightBorder: false;
	//

	property string maxLengthText: '';

	property string cellColor: "transparent";

	property int textMarginHor: Style.marginS;
	property int textLeftMargin: Style.marginS;
	property int textRightMargin: Style.marginS;
	property int textMarginVer: textTopMargin;

	property bool compl: false;

	property string selectedColor: Style.selectedColor;
	// Off for rows that paint their own selection (e.g. rounded list items).
	property bool focusOutlineVisible: Style.enableTableFocusOutline;
	// Solid hover fill (replaces selectedColor * hoverOpacity).
	property string hoverColor: Style.hover;

	readonly property bool isHovered: tableDelegateContainer.tableItem
			&& tableDelegateContainer.tableItem.hoverEnabled
			&& ma.containsMouse

	readonly property bool hasCellColor: tableDelegateContainer.cellColor !== "transparent";
	readonly property bool isAlternatingCell: tableDelegateContainer.tableItem.enableAlternating
			&& tableDelegateContainer.tableItem.alternatingCellColor !== "transparent"
			&& tableDelegateContainer.rowIndex % 2 == 1;

	// The background of the cells of the row, shared by the cells and the cell of the checkbox column.
	// Cells paint it only when hasCellColor is set; otherwise the row's own background shows through.
	readonly property var cellBackgroundColor: tableDelegateContainer.selected ? tableDelegateContainer.selectedColor :
			tableDelegateContainer.isAlternatingCell ? tableDelegateContainer.tableItem.alternatingCellColor : tableDelegateContainer.cellColor;

	readonly property bool isFirstRow: tableDelegateContainer.rowIndex == 0;
	readonly property bool isLastRow: tableDelegateContainer.rowIndex == tableDelegateContainer.tableItem.elementsCount - 1;

	// The separators between the rows, shared by the cells and the cell of the checkbox column.
	readonly property int topSeparatorHeight: tableDelegateContainer.rowIndex > 0 || (tableDelegateContainer.isFirstRow && tableDelegateContainer.visibleTopBorderFirst) ? tableDelegateContainer.horizontalBorderSize : 0;
	readonly property int bottomSeparatorHeight: tableDelegateContainer.isLastRow && tableDelegateContainer.visibleBottomBorderLast ? tableDelegateContainer.horizontalBorderSize : 0;

	// Cells of the row are picked for copying; the frame over them is made when first needed.
	readonly property bool hasSelectedCells: tableDelegateContainer.tableItem
			&& tableDelegateContainer.tableItem.cellSelectionManager.active
			&& tableDelegateContainer.tableItem.cellSelectionManager.revision > 0
			&& tableDelegateContainer.tableItem.cellSelectionManager.isRowInSelection(tableDelegateContainer.rowIndex);
	readonly property bool hasCellCursor: tableDelegateContainer.tableItem
			&& tableDelegateContainer.tableItem.cellSelectionManager.active
			&& tableDelegateContainer.rowIndex === tableDelegateContainer.tableItem.cellSelectionManager.cursorRow;
	readonly property bool showsCellSelection: tableDelegateContainer.hasSelectedCells || tableDelegateContainer.hasCellCursor;
	property Item cellSelectionItem: null;

	onShowsCellSelectionChanged: {
		if (tableDelegateContainer.showsCellSelection && !tableDelegateContainer.cellSelectionItem){
			tableDelegateContainer.cellSelectionItem = cellSelectionComp.createObject(tableDelegateContainer);
		}
	}

	// Priority: selected > hover > zebra stripe > transparent.
	function rowBackgroundColor(){
		if (tableDelegateContainer.selected)
			return tableDelegateContainer.selectedColor
		if (tableDelegateContainer.isHovered)
			return tableDelegateContainer.hoverColor
		if (tableDelegateContainer.tableItem
				&& tableDelegateContainer.tableItem.enableAlternating
				&& (tableDelegateContainer.rowIndex % 2 === 1))
			return tableDelegateContainer.tableItem.alternatingColor
		return "transparent"
	}
	
	property  Component cellDelegate: tableItem ? tableItem.cellDelegate : cellDelegateDefault;
	property  Component cellDelegateDefault: TableCellDelegate {};
	
	signal clicked();
	signal rightButtonMouseClicked(int mX, int mY);
	signal doubleClicked(int mX, int mY);
	signal widthRecalc();
	signal reused();
	
	Component.onCompleted: {
		tableDelegateContainer.compl = true;
	}
	
	Component.onDestruction: {
		if (tableItem){
			tableItem.selectionChanged.disconnect(tableDelegateContainer.onSelectionChanged);
			tableItem.elementsChanged.disconnect(tableDelegateContainer.onElementsChanged);
			tableItem.checkedItemsChanged.disconnect(tableDelegateContainer.checkedItemsChanged);
			tableItem.properties.visibleItemsChanged.disconnect(tableDelegateContainer.visibleItemsChanged);
			tableItem.properties.stateItemsChanged.disconnect(tableDelegateContainer.enabledItemsChanged);
		}
	}
	
	ListView.onReused: {
		tableDelegateContainer.reused()
	}
	
	onCellDecoratorChanged: {
		if (tableDelegateContainer.tableItem.cellDecorator){
			tableDelegateContainer.setBorderParams();
		}
	}
	
	onClicked: {
		if (tableItem){
			tableItem.clicked(rowIndex);
		}
	}
	
	onDoubleClicked: {
		if (tableItem){
			let retId = model.id || model.Id || ""
			tableItem.doubleClicked(retId, model.index)
		}
	}
	
	onRightButtonMouseClicked: {
		var point = mapToItem(null, mX, mY);
		
		if (tableItem){
			tableItem.rightButtonMouseClicked(point.x, point.y);
		}
	}
	
	onTableItemChanged: {
		if (tableItem){
			checkedItemsChanged()
			onSelectionChanged(tableItem.getSelectedIndexes());
			tableItem.checkedItemsChanged.connect(tableDelegateContainer.checkedItemsChanged);

			tableItem.selectionChanged.connect(tableDelegateContainer.onSelectionChanged);
			tableItem.elementsChanged.connect(tableDelegateContainer.onElementsChanged);
			tableItem.properties.visibleItemsChanged.connect(tableDelegateContainer.visibleItemsChanged);
			tableItem.properties.stateItemsChanged.connect(tableDelegateContainer.enabledItemsChanged);
			ma.visible = tableItem.hoverEnabled
			if (tableItem.checkable){
				tableDelegateContainer.createCheckBox()
			}
		}
	}

	// The checkbox is made when the table becomes checkable, so a row built before that gets it too.
	property Item checkBoxItem: null;

	function createCheckBox(){
		if (!tableDelegateContainer.checkBoxItem){
			tableDelegateContainer.checkBoxItem = checkBox.createObject(tableDelegateContainer)
		}
	}

	Connections {
		target: tableDelegateContainer.tableItem;

		function onCheckableChanged(){
			if (tableDelegateContainer.tableItem.checkable){
				tableDelegateContainer.createCheckBox()
			}
		}
	}
	
	onColumnCountChanged: {
		if(tableDelegateContainer.tableItem.wrapMode_deleg !== Text.NoWrap){
			setCellHeightModelDefault();
			if(pauseHeight){
				pauseHeight.restart()
			}
		}
	}

	onReused: {
		tableDelegateContainer.onSelectionChanged(tableItem.getSelectedIndexes())
	}
	
	function onSelectionChanged(selection){
		if (!tableDelegateContainer || !tableDelegateContainer.tableItem){
			return;
		}
		
		tableDelegateContainer.selected = selection.includes(rowIndex);
	}

	function onElementsChanged(){
		if (!tableDelegateContainer || !tableItem){
			return;
		}
		
		let selection = tableItem.getSelectedIndexes()
		selected = selection.includes(rowIndex);
	}
	
	function getItemData(){
		return model;
	}
	
	function setBorderParams(){
		if(tableDelegateContainer.tableItem.cellDecorator.isValidData("BorderColorHorizontal")){
			tableDelegateContainer.borderColorHorizontal = tableDelegateContainer.tableItem.cellDecorator.getData("BorderColorHorizontal");
		}
		if(tableDelegateContainer.tableItem.cellDecorator.isValidData("BorderColorVertical")){
			tableDelegateContainer.borderColorVertical = tableDelegateContainer.tableItem.cellDecorator.getData("BorderColorVertical");
		}
		if(tableDelegateContainer.tableItem.cellDecorator.isValidData("HorizontalBorderSize")){
			tableDelegateContainer.horizontalBorderSize = tableDelegateContainer.tableItem.cellDecorator.getData("HorizontalBorderSize");
		}
		if(tableDelegateContainer.tableItem.cellDecorator.isValidData("VerticalBorderSize")){
			tableDelegateContainer.verticalBorderSize = tableDelegateContainer.tableItem.cellDecorator.getData("VerticalBorderSize");
		}
		if(tableDelegateContainer.tableItem.cellDecorator.isValidData("VisibleLeftBorderFirst")){
			tableDelegateContainer.visibleLeftBorderFirst = tableDelegateContainer.tableItem.cellDecorator.getData("VisibleLeftBorderFirst");
		}
		if(tableDelegateContainer.tableItem.cellDecorator.isValidData("VisibleRightBorderLast")){
			tableDelegateContainer.visibleRightBorderLast = tableDelegateContainer.tableItem.cellDecorator.getData("VisibleRightBorderLast");
		}
		if(tableDelegateContainer.tableItem.cellDecorator.isValidData("VisibleTopBorderFirst")){
			tableDelegateContainer.visibleTopBorderFirst = tableDelegateContainer.tableItem.cellDecorator.getData("VisibleTopBorderFirst");
		}
		if(tableDelegateContainer.tableItem.cellDecorator.isValidData("VisibleBottomBorderLast")){
			tableDelegateContainer.visibleBottomBorderLast = tableDelegateContainer.tableItem.cellDecorator.getData("VisibleBottomBorderLast");
		}
		if(tableDelegateContainer.tableItem.cellDecorator.isValidData("WrapMode")){
			tableDelegateContainer.wrapMode = tableDelegateContainer.tableItem.cellDecorator.getData("WrapMode");
		}
		if(tableDelegateContainer.tableItem.cellDecorator.isValidData("IsRightBorder")){
			tableDelegateContainer.isRightBorder = tableDelegateContainer.tableItem.cellDecorator.getData("IsRightBorder");
		}
		if(tableDelegateContainer.tableItem.cellDecorator.isValidData("ElideMode")){
			tableDelegateContainer.elideMode = tableDelegateContainer.tableItem.cellDecorator.getData("ElideMode");
		}
		if(tableDelegateContainer.tableItem.cellDecorator.isValidData("Color")){
			tableDelegateContainer.cellColor = tableDelegateContainer.tableItem.cellDecorator.getData("Color");
		}
	}
	
	function setHeightModelElememt(index_,height_){
		if(!tableDelegateContainer.tableItem || !tableDelegateContainer.tableItem.canFitHeight ){
			return;
		}
		if(tableDelegateContainer.tableItem.wrapMode_deleg == Text.NoWrap){
			return;
		}
		
		if(index_ < heightModel.count){
			heightModel.setProperty(index_, "cellHeight", height_);
		}
		if(pauseHeight){
			pauseHeight.restart();
		}
	}
	
	function setCellHeightModelDefault(){
		if(!tableDelegateContainer.tableItem || !tableDelegateContainer.tableItem.canFitHeight ){
			return;
		}
		heightModel.clear();
		for(var i = 0; i < tableDelegateContainer.columnCount; i++){
			heightModel.append({"cellHeight": tableDelegateContainer.minHeight})
		}
	}
	
	function setCellHeight(){
		if(!tableDelegateContainer.tableItem || !tableDelegateContainer.tableItem.canFitHeight ){
			return;
		}
		if(tableDelegateContainer.tableItem.wrapMode_deleg == Text.NoWrap){
			return;
		}
		
		var maxVal = 0;
		for(var i = 0; i < heightModel.count; i++){
			var currVal = heightModel.get(i).cellHeight;
			if(currVal > maxVal){
				maxVal = currVal;
			}
		}
		tableDelegateContainer.height = Math.max(maxVal, tableDelegateContainer.minHeight);
	}
	
	function checkedItemsChanged(){
		if (tableItem && model){
			let ok = tableItem.getCheckedItems().includes(model.index);
			checkedState = ok ? Qt.Checked : Qt.Unchecked;
		}
	}
	
	function visibleItemsChanged(){
		if (tableItem && model){
			visible = tableItem.properties.itemIsVisible(model.index);
		}
	}
	
	function enabledItemsChanged(){
		if (tableItem && model){
			enabled = tableItem.properties.itemIsEnabled(model.index);
			
			readOnly = !enabled;
		}
	}
	
	PauseAnimation {
		id: pauseHeight;
		
		duration: 100;
		onFinished: {
			tableDelegateContainer.setCellHeight();
		}
	}
	
	ListModel{
		id: heightModel;
	}

	// Solid row background behind cells (z below content). Never uses opacity —
	// semi-transparent overlays used to sit above the row and wash out text.
	Rectangle {
		id: backgroundRect

		anchors.fill: parent
		z: -1
		color: tableDelegateContainer.rowBackgroundColor()
		border.width: tableDelegateContainer.focusOutlineVisible && tableDelegateContainer.selected && tableDelegateContainer.tableItem && tableDelegateContainer.tableItem.selectedIndex === tableDelegateContainer.rowIndex ? 1 : 0
		border.color: Style.focusRingColor
	}
	
	TableSelectionManager {
		id: selectionManager
		table: tableDelegateContainer.tableItem
	}
	
	Keys.onPressed: {
		if (tableDelegateContainer.tableItem.cellSelectionEnabled){
			tableDelegateContainer.tableItem.handleKey(event);
		}
		else{
			selectionManager.onKeysEvent(event);
		}
	}
	
	MouseArea {
		id: ma;
		objectName: "MouseArea";

		anchors.fill: parent;
		hoverEnabled: true;

		acceptedButtons: Qt.AllButtons;

		onClicked: {
			// Before the handlers: a dialog or a document opened by them takes the focus
			tableDelegateContainer.forceActiveFocus();

			// With cell selection a click may be about the cells only
			let selectsRow = true;
			if (tableDelegateContainer.tableItem.cellSelectionEnabled && (mouse.button === Qt.LeftButton || mouse.button === Qt.RightButton)){
				let cells = tableDelegateContainer.tableItem.cellSelectionManager;
				let columnId = cells.getColumnIdAt(mouse.x - tableDelegateContainer.tableItem.checkColumnWidth);
				selectsRow = cells.onCellClicked(tableDelegateContainer.rowIndex, columnId, mouse.button, mouse.modifiers);
			}

			if (mouse.button === Qt.RightButton){
				tableDelegateContainer.rightButtonMouseClicked(this.mouseX, this.mouseY);
			}
			tableDelegateContainer.clicked();

			if (selectsRow && tableDelegateContainer.tableItem.selectable){
				selectionManager.onMouseEvent(mouse, tableDelegateContainer.rowIndex);
			}

			mouse.accepted = false;
		}

		onDoubleClicked: {
			if (mouse.button === Qt.RightButton){
				return;
			}

			tableDelegateContainer.forceActiveFocus();
			tableDelegateContainer.doubleClicked(this.mouseX, this.mouseY);

			if (tableDelegateContainer.tableItem.selectable){
				selectionManager.onMouseEvent(mouse, tableDelegateContainer.rowIndex);
			}

			mouse.accepted = false;
		}
	}
	
	Component {
		id: cellSelectionComp;

		TableCellSelectionFrame {
			anchors.fill: parent;
			anchors.leftMargin: tableDelegateContainer.tableItem.checkColumnWidth;
			z: 1;

			visible: tableDelegateContainer.showsCellSelection;
			selectionManager: tableDelegateContainer.tableItem.cellSelectionManager;
			rowIndex: tableDelegateContainer.rowIndex;
		}
	}

	Component{
		id: checkBox;

		CheckBox {
			// Test instrumentation: distinguishes this row-level check toggle from the row's own
			// "MouseArea" (both live under the same "TableRow_<index>" container) so GUI tests can
			// address it unambiguously via [objectName="TableRow_i"] [objectName="RowCheckBox"]
			// [objectName="MouseArea"]. Inert - no runtime/visual effect.
			objectName: "RowCheckBox";
			z: 1000;

			anchors.top: parent.top;
			anchors.topMargin: (tableDelegateContainer.contentHeight - height) / 2;
			anchors.left: parent.left;
			anchors.leftMargin: Style.marginM;
			
			visible: tableDelegateContainer.tableItem ? tableDelegateContainer.tableItem.checkable : false;
			isActive: !tableDelegateContainer.readOnly;
			
			property int rowCheckedState: tableDelegateContainer.checkedState;
			property bool block: false;
			onRowCheckedStateChanged: {
				block = true;
				if (checkState != rowCheckedState){
					checkState = rowCheckedState;
				}
				block = false;
			}
			
			onCheckStateChanged: {
				if (checkState == Qt.Checked){
					tableDelegateContainer.tableItem.checkItem(tableDelegateContainer.rowIndex);
				}
				else{
					tableDelegateContainer.tableItem.uncheckItem(tableDelegateContainer.rowIndex);
				}
			}
		}
	}
}
