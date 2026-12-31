import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0
import imtgui 1.0

ViewBase {
	id: collectionViewBaseContainer;
	
	clip: true;
	
	property string collectionId;
	
	property alias table: tableInternal;
	property bool hasPagination: true;
	property bool hasFilter: true;
	
	property bool hasSort: true;
	property bool canResetFilters: true;
	property bool headerRightClickEnabled: true;
	property alias isMultiCheckable: tableInternal.isMultiCheckable;
	//! The user can pick cells and columns and copy them, for example into a spreadsheet; off by default.
	property alias cellSelectionEnabled: tableInternal.cellSelectionEnabled;
	
	property alias filterMenu: filterMenu_;
	property alias loading: loading_;
	// Tracks the request itself rather than the loading indicator, which is
	// held back by loadingIndicatorDelay - during that window an empty table
	// is still an unanswered request, not an empty collection.
	property bool updating: false;
	property bool contentLoaded: false;
	// Why the list could not be loaded, empty while it loads fine
	property string loadErrorMessage: "";
	property bool filterMenuVisible: collectionViewBaseContainer.hasFilter;
	property alias pagination: pagination_;
	property alias elementsCount: tableInternal.elementsCount;
	property alias tableRowDelegate: tableInternal.rowDelegate
	property alias scrollbarItem: tableInternal.scrollbarItem
	property alias scrollbarItemHoriz: tableInternal.scrollbarItemHoriz

	property CollectionFilter collectionFilter: CollectionFilter {}
	property DocCollectionFilter documentCollectionFilter: DocCollectionFilter {}
	property IdSelectionManager selectionManager: IdSelectionManager {}

	property Component dataControllerComp: Component{CollectionDataController{}}
	property var dataController: null;
	
	signal selectedIndexChanged(int index);
	signal tableViewParamsAccepted();
	
	signal elementsChanged();
	signal headersChanged();
	signal tableDecoratorChanged()

	signal filterChanged(string filterId, var filterValue);
	
	signal selectionChanged(var ids, var indexes);
	signal checkedItemsChanged();
	// The list could not be loaded, the user asks to load it again
	signal retryRequested();
	signal rightButtonMouseClicked(int mouseX, int mouseY);
	signal doubleClicked(string id, int index);

	property bool activeFilter: false
	property int activeFilterCount: 0
	property int contentHeight: filterArea.height + (tableInternal.headerHeight + tableInternal.contentHeight) + paginationObj.height
	
	Component.onCompleted: {
		tableInternal.focus = true;
	}

	QtObject {
		id: internal
		function checkActiveFilter(){
			collectionViewBaseContainer.activeFilter = collectionViewBaseContainer.hasActiveFilter() || collectionViewBaseContainer.filterMenu.hasActiveFilter()

			let count = collectionViewBaseContainer.filterMenu.activeFilterCount()
			let collectionFilter = collectionViewBaseContainer.collectionFilter
			if (collectionFilter && collectionFilter.getTextFilter() !== ""){
				count = count + 1
			}

			collectionViewBaseContainer.activeFilterCount = count
		}
	}
	
	function onModelChanged(){}
	
	// One selected row is what the user is working on: EntityContext hands it to e.g. the support assistant.
	function reportEntityContext(selectedIndexes){
		if (!collectionViewBaseContainer.visible || collectionViewBaseContainer.collectionId === ""){
			return
		}

		let elements = tableInternal.elements
		if (!elements || !selectedIndexes || selectedIndexes.length !== 1){
			EntityContext.clearSelection()
			return
		}

		let index = selectedIndexes[0]
		let objectId = elements.getData("id", index)
		if (!objectId){
			EntityContext.clearSelection()
			return
		}

		let typeId = elements.containsKey && elements.containsKey("typeId", index) ? elements.getData("typeId", index) : ""
		let name = ""
		let nameKeys = ["name", "title", "m_name", "m_title"]
		for (let i = 0; i < nameKeys.length && !name; i++){
			if (elements.containsKey && elements.containsKey(nameKeys[i], index)){
				name = elements.getData(nameKeys[i], index)
			}
		}

		EntityContext.select(collectionViewBaseContainer.collectionId, String(objectId), typeId ? String(typeId) : "", name ? String(name) : "")
	}

	function getSelectedIds(){
		return selectionManager.selectedIds
	}
	
	function hasActiveFilter(){
		if (collectionFilter){
			return !collectionFilter.isEmpty()
		}
		
		return false
	}
	
	function registerFieldFilterDelegate(filterId, filterDelegateComp){
		filterMenu_.registerFieldFilterDelegate(filterId, filterDelegateComp)
	}

	function setFilterDependency(filterId, dependsOnFilterId){
		filterMenu_.setFilterDependency(filterId, dependsOnFilterId)
	}

	Item {
		id: filterArea;

		anchors.top: parent.top;
		anchors.left: parent.left;
		anchors.right: parent.right;

		z: 1;

		clip: !collectionViewBaseContainer.filterMenuVisible;

		height: collectionViewBaseContainer.filterMenuVisible ? (filterMenu_.height + 2 * Style.marginM) : 0;

	FilterMenu {
		id: filterMenu_;
		anchors.top: parent.top;
		anchors.topMargin: Style.marginM;
		anchors.left: parent.left;
		anchors.right: parent.right;
		canResetFilters: collectionViewBaseContainer.canResetFilters
		complexFilter: collectionViewBaseContainer.collectionFilter;
		documentFilter: collectionViewBaseContainer.documentCollectionFilter;
		onClose: {
			collectionViewBaseContainer.filterMenuVisible = false;
		}

		onFilterChanged: {
			let collectioFilter = collectionViewBaseContainer.collectionFilter
			if (collectioFilter){
				let sortingInfo = collectioFilter.getSortingInfo()
				if (sortingInfo){
					tableInternal.changeSortingInfo(sortingInfo.m_fieldId, sortingInfo.m_sortingOrder)
				}
			}

			internal.checkActiveFilter()
			collectionViewBaseContainer.doUpdateGui();
		}

		onClearAllFilters: {
			if (collectionViewBaseContainer.collectionFilter){
				collectionViewBaseContainer.collectionFilter.clearAllFilters(beQuiet)
			}

			if (collectionViewBaseContainer.documentCollectionFilter){
				collectionViewBaseContainer.documentCollectionFilter.clear(beQuiet)
			}

			tableInternal.clearSortingInfo(beQuiet)
			if (collectionViewBaseContainer.collectionFilter && tableInternal.currentHeaderId !== ""){
				collectionViewBaseContainer.collectionFilter.setSortingInfo(tableInternal.currentHeaderId, tableInternal.currentSortOrder)
			}
		}
	}
	}

	onHeadersChanged: {
		table.tableViewParams.clear();
		
		for (let i = 0; i < table.headers.getItemsCount(); i++){
			let headerId = table.getHeaderId(i);
			if (!table.tableViewParams.headerIsExists(headerId)){
				table.tableViewParams.setHeaderSize(headerId, -1);
				table.tableViewParams.setHeaderVisible(headerId, !table.hiddenHeaderIds.includes(headerId));
				table.tableViewParams.setHeaderOrder(headerId, i);
			}
		}

		if (table.hiddenHeaderIds.length > 0){
			table.updateWidthFromViewParams();
		}
	}
	
	Rectangle {
		id: backgroundTable;
		anchors.top: filterArea.bottom;
		anchors.left: parent.left;
		anchors.topMargin: 0;
		anchors.bottom: paginationObj.top;
		width: tableInternal.columnCount > 0 && tableInternal.minWidth * tableInternal.columnCount < parent.width ? tableInternal.minWidth * tableInternal.columnCount : parent.width;
		color: Style.baseColor;
		
		TreeItemModel{
			id: tableDecoratorModel;
			
			property bool compl: false;
			property bool complCompl: tableDecoratorModel.compl && loaderTableDecorator.compl && tableInternal.headersCompl;
			
			Component.onCompleted: {
				tableDecoratorModel.compl = true;
			}
			
			onComplComplChanged: {
				if(tableDecoratorModel.complCompl){
					tableDecoratorModel.apply();
				}
			}
			
			function apply(){
				var tableDecorator = loaderTableDecorator.item;
				if (!tableDecorator){
					return;
				}
				var count = tableInternal.headers.getItemsCount();
				
				if(tableDecorator.getItemsCount()){
					tableDecoratorModel.clear();
					
					var headers = tableDecoratorModel.addTreeModel("Headers");
					var cells = tableDecoratorModel.addTreeModel("Cells");
					var cellWidth = tableDecoratorModel.addTreeModel("CellWidth");
					
					var general;
					if(tableDecorator.isValidData("General")){
						general = tableDecorator.getTreeItemModel("General")
						let keys = general.getKeys();
						for(let i = 0; i < keys.length; i++){
							if(tableInternal[keys[i]] !== undefined){
								tableInternal[keys[i]] = general.getData(keys[i]);
							}
						}
					}
					
					for(let i = 0; i < count; i++){
						headers.insertNewItem();
						cells.insertNewItem();
						cellWidth.insertNewItem();
						headers.copyItemDataFromModel(i,tableDecorator.getTreeItemModel("Headers"));
						cells.copyItemDataFromModel(i,tableDecorator.getTreeItemModel("Cells"));
						//cellWidth.copyItemDataFromModel(i,tableDecorator.getTreeItemModel("CellWidth"));
						var widthVal = tableDecorator.getTreeItemModel("CellWidth").isValidData("Width",i) ?
									tableDecorator.getTreeItemModel("CellWidth").getData("Width",i) : -1;
						cellWidth.setData("Width", widthVal,i);
						
					}
					
					// Reset first: the same model object would not trigger onTableDecoratorChanged
					tableInternal.tableDecorator = null;
					tableInternal.tableDecorator = tableDecoratorModel;
				}
			}
		}
		
		Loader{
			id: loaderTableDecorator;
			sourceComponent: Style.collectionTableDecorator;
			
			property bool compl: false;
			
			onLoaded: {
				if(loaderTableDecorator.item){
					if (loaderTableDecorator.compl){
						// Reloaded after a theme change; complCompl does not change, so apply explicitly
						if (tableDecoratorModel.complCompl){
							tableDecoratorModel.apply();
						}
					}
					else{
						loaderTableDecorator.compl = true;
					}
				}
			}
		}
		
		// Decorator copies Style colors once on creation, so recreate it when the theme arrives
		Connections {
			target: Style
			function onThemeApplied(){
				loaderTableDecorator.active = false;
				loaderTableDecorator.active = true;
			}
		}
		
		Table {
			id: tableInternal;
			anchors.left: parent.left;
			anchors.right: tableRightPanel.left;
			anchors.top: parent.top;
			anchors.bottom: parent.bottom;
			hasFilter: collectionViewBaseContainer.hasFilter;
			hasSort: collectionViewBaseContainer.hasSort;
			scrollbarVisible: false;
			canSetBorderParams: true;
			canSetBorderParams_deleg: true;
			canMoveColumns: true;
			scrollbarRightMargin: collectionViewBaseContainer.hasFilter ? -20 : 0;
			verticalBorderHeight: headerHeight / 2;
			verticalBorderSize: 1;
			visibleLeftBorderFirst: false;
			borderColorVertical: Style.borderColor;
			
			property real minWidth: 1000000;
			property bool headersCompl: false;
			property bool selectionBlock: false
			
			onSelectionChanged: {
				if (selectionBlock){
					return
				}

				let count = !elements ? 0 : elements.getItemsCount()
				if (count > 0){
					let selectedIds = []
					for (let i = 0; i < selection.length; i++){
						let elementId = elements.getData("id", selection[i])
						selectedIds.push(elementId)
					}
					collectionViewBaseContainer.selectionManager.selectMultiple(selectedIds)
				}
				else{
					collectionViewBaseContainer.selectionManager.clear()
				}
				
				collectionViewBaseContainer.selectionChanged(collectionViewBaseContainer.selectionManager.selectedIds, selectionManager.selectedIndexes);
				collectionViewBaseContainer.reportEntityContext(selection);
			}
			
			onCheckedItemsChanged: {
				collectionViewBaseContainer.checkedItemsChanged();
			}
			
			onElementsChanged: {
				tableInternal.restoreSelection()

				collectionViewBaseContainer.elementsChanged();
			}

			// Keeps only the selected ids still on this page: rows that went to another page (sorting, filtering)
			// are not shown as selected, and commands like Edit or Remove must not act on them.
			function restoreSelection(){
				let count = !tableInternal.elements ? 0 : tableInternal.elements.getItemsCount()
				let selectedIndexes = []
				let selectedIds = []
				for (let i = 0; i < count; i++){
					let elementId = tableInternal.elements.getData("id", i)
					if (collectionViewBaseContainer.selectionManager.isSelected(elementId)){
						selectedIndexes.push(i)
						selectedIds.push(elementId)
					}
				}

				let idsChanged = selectedIds.length !== collectionViewBaseContainer.selectionManager.selectedIds.length
				if (idsChanged){
					collectionViewBaseContainer.selectionManager.selectMultiple(selectedIds)
				}

				if (!tableInternal.selectionManager.arraysEqual(tableInternal.getSelectedIndexes(), selectedIndexes)){
					tableInternal.selectionBlock = true
					tableInternal.resetSelection()
					tableInternal.selectionManager.selectMultiple(selectedIndexes)
					tableInternal.selectionBlock = false
				}

				if (idsChanged){
					collectionViewBaseContainer.selectionChanged(collectionViewBaseContainer.selectionManager.selectedIds, selectedIndexes)
				}
			}
			
			onHeadersChanged: {
				collectionViewBaseContainer.headersChanged();
				if(tableInternal.headers.getItemsCount()){
					tableInternal.headersCompl = true;
				}
			}

			onTableDecoratorChanged: {
				collectionViewBaseContainer.tableDecoratorChanged();
			}
			
			onHeaderRightMouseClicked: {
				if (collectionViewBaseContainer.cellSelectionEnabled){
					collectionViewBaseContainer.openHeaderMenu(headerId, mouseX, mouseY);
				}
				else if (collectionViewBaseContainer.headerRightClickEnabled){
					ModalDialogManager.openDialog(tableHeaderParamComp, {});
				}
			}
			
			onRightButtonMouseClicked: {
				collectionViewBaseContainer.rightButtonMouseClicked(mouseX, mouseY);
			}
			
			onDoubleClicked: {
				collectionViewBaseContainer.doubleClicked(id, index);
			}
			
			onSortingChanged: {
				if (collectionViewBaseContainer.collectionFilter){
					collectionViewBaseContainer.collectionFilter.setSortingInfo(headerId, sortOrder);
					collectionViewBaseContainer.collectionFilter.filterChanged();
				}
			}
		}
		

		// Nothing in the list, said plainly. An empty table used to be a header
		// with blank space under it, which reads the same whether the collection
		// has nothing in it or the filters have hidden everything - and those two
		// want completely different things from the reader.
		Column {
			id: emptyState;

			anchors.left: parent.left;
			anchors.right: tableRightPanel.left;
			anchors.verticalCenter: parent.verticalCenter;
			anchors.verticalCenterOffset: tableInternal.headerHeight / 2;

			spacing: Style.marginM;

			visible: tableInternal.elementsCount === 0 && !loading_.visible
					&& collectionViewBaseContainer.contentLoaded && !collectionViewBaseContainer.updating;

			readonly property bool filtered: collectionViewBaseContainer.activeFilterCount > 0;
			readonly property bool failed: collectionViewBaseContainer.loadErrorMessage !== "";

			function getIconName(){
				if (emptyState.failed){
					return "Icons/Error"
				}

				return emptyState.filtered ? "Icons/Filter" : "Icons/Table"
			}

			function getTitle(){
				if (emptyState.failed){
					return qsTr("Unable to load the list")
				}

				return emptyState.filtered ? qsTr("Nothing matches the filters") : qsTr("Nothing here yet")
			}

			function getDescription(){
				if (emptyState.failed){
					return collectionViewBaseContainer.loadErrorMessage
				}

				return emptyState.filtered
					? qsTr("Active filters: %1").arg(collectionViewBaseContainer.activeFilterCount)
					: qsTr("Items added to this collection will show up here.")
			}

			Image {
				anchors.horizontalCenter: parent.horizontalCenter;

				width: Style.iconSizeL;
				height: width;
				sourceSize.width: width;
				sourceSize.height: height;
				source: "qrc:/" + Style.getIconPath(emptyState.getIconName(), Icon.State.On, Icon.Mode.Disabled);
			}

			BaseText {
				anchors.horizontalCenter: parent.horizontalCenter;

				width: Math.min(parent.width - 2 * Style.marginXL, Style.sizeHintM);
				horizontalAlignment: Text.AlignHCenter;
				text: emptyState.getTitle();
				font.pixelSize: Style.fontSizeL;
				color: Style.textColor;
				wrapMode: Text.WordWrap;
			}

			BaseText {
				anchors.horizontalCenter: parent.horizontalCenter;

				width: Math.min(parent.width - 2 * Style.marginXL, Style.sizeHintM);
				horizontalAlignment: Text.AlignHCenter;
				text: emptyState.getDescription();
				color: Style.subtitleColor;
				wrapMode: Text.WordWrap;
			}

			Button {
				anchors.horizontalCenter: parent.horizontalCenter;

				visible: emptyState.failed;
				text: qsTr("Try again");
				widthFromDecorator: true;

				onClicked: {
					collectionViewBaseContainer.retryRequested();
				}
			}

			// Offered only when the filters are what emptied the list - the way
			// back out, without hunting for the panel first.
			ToolbarButton {
				anchors.horizontalCenter: parent.horizontalCenter;

				visible: !emptyState.failed && emptyState.filtered && collectionViewBaseContainer.canResetFilters;
				text: qsTr("Clear all filters");
				iconSource: "qrc:/" + Style.getIconPath("Icons/FilterReset", Icon.State.On, Icon.Mode.Normal);

				onClicked: {
					collectionViewBaseContainer.filterMenu.clearAllFilters(true);
					collectionViewBaseContainer.filterMenu.filterChanged();
				}
			}
		}
		Item {
			id: tableRightPanel;
			anchors.top: parent.top;
			anchors.right: parent.right;
			anchors.bottom: parent.bottom;
			width: collectionViewBaseContainer.hasFilter ? 35 : 0;
			visible: tableInternal.width > 0 && tableInternal.columnCount > 0;
			
			Item {
				id: filterItem;
				anchors.top: parent.top;
				width: parent.width;
				height: tableInternal.headerHeight;

				// Open or shut, and how many filters are on: two different things,
				// which the button used to conflate into one icon that changed
				// shade. The panel being open is the tinted disc; the filters that
				// are on are the number on the badge - the only thing left saying
				// so once the panel is shut.
				ToolButton {
					id: iconFilter;
					objectName: "FilterVisible"
					anchors.centerIn: parent;
					width: Style.buttonWidthL;
					height: width;
					visible: collectionViewBaseContainer.hasFilter;
					// Named by the card below rather than by the stock tooltip: this
					// button lives against the right edge, and a tooltip that opens
					// rightwards has nowhere to go.
					// A plain funnel, in both states. It used to be a funnel with a
					// pencil when shut - which reads as "edit a filter" - and a funnel
					// with a tick when something was on, a job the count badge now does
					// properly. The funnel says "filters"; the disc behind it says the
					// panel is open; the badge says how many are working.
					icon.source: "qrc:/" + Style.getIconPath("Icons/Filter", Icon.State.On,
						collectionViewBaseContainer.activeFilter ? Icon.Mode.Selected : Icon.Mode.Normal)
					onClicked: {
						collectionViewBaseContainer.filterMenuVisible = !collectionViewBaseContainer.filterMenuVisible;
					}
					decorator: Component {
						ToolButtonDecorator {
							// Matched to the reset button in the panel: same button size,
							// same glyph size, so the pair reads as one control.
							radius: height / 2
							color: collectionViewBaseContainer.filterMenuVisible ? Style.selectedColor
								: baseElement && baseElement.hovered ? Style.hover : "transparent"
							// A ring while anything is filtering, so the button carries
							// the state even at a glance and even without the badge.
							border.width: collectionViewBaseContainer.activeFilterCount > 0 ? 1 : 0
							border.color: Style.titleColor
						}
					}

					// Above the decorator, which is built after this and would
					// otherwise be painted over it.
					Rectangle {
						anchors.right: parent.right;
						anchors.top: parent.top;

						z: 1;

						width: Math.max(Style.iconSizeXS + Style.spacingXS, badgeText.implicitWidth + Style.spacingXS);
						height: Style.iconSizeXS + Style.spacingXS;
						radius: height / 2;
						visible: collectionViewBaseContainer.activeFilterCount > 0;
						color: Style.titleColor;

						// Filled to the badge and aligned in both directions. Centred
						// by anchor alone the glyph sat off to one side of a circle
						// barely wider than itself.
						BaseText {
							id: badgeText;

							anchors.fill: parent;

							horizontalAlignment: Text.AlignHCenter;
							verticalAlignment: Text.AlignVCenter;
							text: "" + collectionViewBaseContainer.activeFilterCount;
							font.family: Style.fontFamilyBold;
							font.pixelSize: Style.fontSizeXS;
							color: Style.baseColor;
						}
					}
				}

			// Names the button, in the same card the navigation rail uses, but
			// pointing the other way: this button sits against the right edge, so
			// the card comes out to its left with the tip on its own right side.
			Item {
				id: filterHint;

				anchors.right: filterItem.left;
				anchors.rightMargin: Style.spacingXS;
				anchors.verticalCenter: filterItem.verticalCenter;

				z: 200;

				width: hintBody.width + Style.spacingS;
				height: Style.controlHeightM;

				visible: filterHint.wanted;

				Rectangle {
					id: hintArrow;

					// Centred on the body's edge, so the body covers the inner half
					// and only a triangle shows. Centred on the item's edge instead,
					// nothing covered it and the whole square stood there as a lozenge.
					x: hintBody.width - width / 2;
					z: -1;

					anchors.verticalCenter: parent.verticalCenter;

					width: Style.marginM;
					height: width;
					rotation: 45;
					color: hintBody.color;
				}

				Rectangle {
					id: hintBody;

					anchors.left: parent.left;
					anchors.verticalCenter: parent.verticalCenter;

					width: hintLabel.width + 2 * Style.marginM;
					height: parent.height;
					radius: Style.radiusM;
					color: Style.titleColor;

					BaseText {
						id: hintLabel;

						anchors.centerIn: parent;

						text: collectionViewBaseContainer.filterMenuVisible ? qsTr("Hide filters")
							: collectionViewBaseContainer.activeFilterCount > 0
								? qsTr("Show filters - %1 active").arg(collectionViewBaseContainer.activeFilterCount)
								: qsTr("Show filters");
						font.pixelSize: Style.fontSizeM;
						color: Style.baseColor;
					}
				}

				// Bound, not listened for: a mouse area that switches off never
				// reports the pointer leaving, and a card driven by that signal
				// alone would stay on screen. Read as a condition it goes as soon
				// as the button stops being usable.
				readonly property bool wanted: iconFilter.enabled && iconFilter.visible
					&& iconFilter.mouseArea && iconFilter.mouseArea.containsMouse;
			}
			}
		}
	}
	
	// Wide enough for the translated names of the copy commands
	readonly property int copyMenuWidth: Style.sizeHintXXS + Style.sizeHintBXS / 2;

	// The commands that copy the picked cells or the selected rows, for a context menu
	function addCopyCommands(menuModel){
		collectionViewBaseContainer.addMenuCommand(menuModel, "CopyCells", qsTr("Copy"), "Icons/Copy");
		collectionViewBaseContainer.addMenuCommand(menuModel, "CopyCellsWithHeaders", qsTr("Copy with headers"), "Icons/Copy");
	}

	function addMenuCommand(menuModel, commandId, name, icon){
		let index = menuModel.insertNewItem();

		menuModel.setData("id", commandId, index);
		menuModel.setData("name", name, index);
		menuModel.setData("icon", icon, index);
	}

	// False when the command is not one of addCopyCommands()
	function handleCopyCommand(commandId){
		if (commandId !== "CopyCells" && commandId !== "CopyCellsWithHeaders"){
			return false;
		}

		tableInternal.copyCells(commandId === "CopyCellsWithHeaders");

		return true;
	}

	function openHeaderMenu(headerId, x, y){
		headerMenuModel.clear();
		collectionViewBaseContainer.addMenuCommand(headerMenuModel, "SelectColumn", qsTr("Select column"), "Icons/Table");
		collectionViewBaseContainer.addCopyCommands(headerMenuModel);
		if (collectionViewBaseContainer.headerRightClickEnabled){
			collectionViewBaseContainer.addMenuCommand(headerMenuModel, "ColumnSettings", qsTr("Column settings"), "Icons/Settings");
		}

		ModalDialogManager.openDialog(headerMenuComp, {"x": x, "y": y, "model": headerMenuModel, "headerId": headerId, "itemWidth": collectionViewBaseContainer.copyMenuWidth});
	}

	TreeItemModel {
		id: headerMenuModel;
	}

	Component {
		id: headerMenuComp;

		PopupMenuDialog {
			id: headerMenu;

			property string headerId: "";

			onFinished: {
				if (commandId === ""){
					return;
				}

				if (commandId === "ColumnSettings"){
					ModalDialogManager.openDialog(tableHeaderParamComp, {});
					return;
				}

				// The menu belongs to the column it was opened on, unless that one is picked with others
				if (!tableInternal.cellSelectionManager.isColumnSelected(headerMenu.headerId)){
					tableInternal.cellSelectionManager.selectColumn(headerMenu.headerId);
				}
				tableInternal.elementsList.forceActiveFocus();
				collectionViewBaseContainer.handleCopyCommand(commandId);
			}
		}
	}

	Component {
		id: tableHeaderParamComp;
		
		TableHeaderParamComp{
			tableItem: tableInternal;
			onFinished: {
				if (buttonId === Enums.apply || buttonId === Enums.ok){
					if (contentItem){
						collectionViewBaseContainer.tableViewParamsAccepted();
					}
				}
			}
		}
	}
	
	Rectangle {
		id: paginationObj;
		anchors.bottom: parent.bottom;
		anchors.horizontalCenter: parent.horizontalCenter;
		width: parent.width;
		height: !visible ? 0 : Style.controlHeightM;
		color: pagination_.color;
		visible: collectionViewBaseContainer.hasPagination

		// Sets the paging footer apart from the rows, like a panel edge in VS Code.
		Rectangle {
			anchors.top: parent.top;
			width: parent.width;
			height: 1;
			color: Style.borderColor;
		}

		Pagination {
			id: pagination_;
			anchors.horizontalCenter: parent.horizontalCenter;
			anchors.verticalCenter: parent.verticalCenter;
			pagesSize: 1;
			isCountKnown: collectionViewBaseContainer.contentLoaded || !collectionViewBaseContainer.updating;

			onCurrentIndexChanged: {
				tableInternal.resetSelection();
				collectionViewBaseContainer.doUpdateGui();
			}
			
			onCountElementsChanged: {
				tableInternal.selectedIndex = -1;
				collectionViewBaseContainer.doUpdateGui();
			}
		}
	}

	// Covers the table only: the filters stay readable and usable while rows load.
	SkeletonTableView {
		id: loading_;
		objectName: "LoadingSkeleton"
		anchors.top: backgroundTable.top
		anchors.left: parent.left
		anchors.right: parent.right
		anchors.bottom: paginationObj.bottom
		rowHeight: tableInternal.itemHeight
		columnCount: tableInternal.columnCount > 0 ? Math.min(tableInternal.columnCount, 6) : 4
	}
}
