import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcolgui 1.0
import imtcontrols 1.0
import imtbaseImtBaseTypesSdl 1.0

Item {
	id: root;

	property alias viewId: container.viewId;
	property alias collectionId: container.collectionId;
	
	property alias commandsViewComp: container.commandsViewComp;
	property alias commandsView: container.commandsView;
	
	property alias commandsControllerComp: container.commandsControllerComp;
	property alias commandsController: container.commandsController;
	
	property alias dataControllerComp: container.dataControllerComp;
	property alias dataController: container.dataController;
	
	property alias commandsDelegateComp: container.commandsDelegateComp;
	property alias commandsDelegate: container.commandsDelegate;
	
	property alias collectionFilter: container.collectionFilter;
	property alias documentCollectionFilter: container.documentCollectionFilter;
	property alias table: container.table;
	
	property alias readOnly: container.readOnly;
	property alias filterMenu: container.filterMenu;
	property alias filterMenuVisible: container.filterMenuVisible;
	property alias hasFilter: container.hasFilter;
	property alias hasSort: container.hasSort;
	property alias hasPagination: container.hasPagination;
	property alias elementsCount: container.elementsCount;
	property alias pagination: container.pagination;
	property alias metaInfoView: collectionMetaInfo;
	property alias tableRowDelegate: container.tableRowDelegate;
	//! The user can pick cells and columns and copy them, for example into a spreadsheet; off by default.
	property alias cellSelectionEnabled: container.cellSelectionEnabled;
	property alias scrollbarItem: container.scrollbarItem
	property alias scrollbarItemHoriz: container.scrollbarItemHoriz

	property alias contentColor: container.contentColor;

	property alias dialogManagerView: localView

	property bool visibleMetaInfo: false;
	property bool headerRightClickEnabled: true;
	property bool commandsPanelVisible: true
	property bool loadingDataAfterHeadersReceived: true
	property bool backgroundUpdatesEnabled: false
	property int loadingIndicatorDelay: 0

	// Rows that come with a 'tags' list show it as chips in one column: itemTagsHeaderId, the "tags"
	// column, or after the text of the first column without its own content that is not a link.
	property bool showItemTags: true
	//! Allows removing tags by the cross of a chip in the table and in the meta info panel.
	property bool itemTagsRemovable: true
	//! Item tag chips (and the overflow tooltip) are shown as full pills with names.
	property bool itemTagsExpanded: true
	property string itemTagsHeaderId: ""

	property alias canResetFilters: container.canResetFilters;
	property int metaInfoWidth: Style.sizeHintXXS;
	property alias contentHeight: container.contentHeight

	signal selectedIndexChanged(int index);
	signal elementsChanged();
	signal headersChanged();
	signal tableDecoratorChanged()
	
	/*!
		\qmlsignal selectionChanged(var selectedIds)
		Emitted whenever the selection changes.
		\param selectedIds The array of selected item IDs.
		\param selectedIndexes The array of selected item indexes.
	*/
	signal selectionChanged(var selectedIds, var selectedIndexes);
	signal checkedItemsChanged();
	signal rightButtonMouseClicked(int mouseX, int mouseY);
	signal tableViewParamsAccepted();

	signal commandActivated(string commandId);

	//! A cross of a tag chip in a row was clicked; the owner removes the tag from the entity.
	signal itemTagRemoveRequested(string entityId, string tagId)

	// The entity ID whose metadata is currently shown in the meta info panel, the ID of the currently
	// selected entity (when exactly one is selected), and - while a request is outstanding - the ID of
	// the next entity to request once the current request completes. Kept in sync so tag removal in
	// the panel never targets an entity other than the one whose metadata is actually displayed.
	property string displayedMetaInfoEntityId: ""
	property string selectedSingleId: ""
	property string pendingMetaInfoEntityId: ""
	property string queuedMetaInfoEntityId: ""
	
	LocalizationEvent {
		onLocalizationChanged: {
			if (root.dataController){
				root.dataController.updateModel();
			}
		}
	}
	
	Keys.onPressed: {
		if (event.key === Qt.Key_Delete && root.visible){
			container.commandsDelegate.commandHandle("Remove");
		}
	}

	Shortcut {
		sequence: "F2"
		enabled: root.visible
		onActivated: {
			container.commandsDelegate.commandHandle("Rename")
		}
	}
	
	onWidthChanged: {
		if (!visibleMetaInfo){
			return
		}
		
		collectionMetaInfo.width = width / 5 <= metaInfoWidth ? 0 : metaInfoWidth
	}

	Component.onCompleted: {
		registerFilter("ComplexFilter", root.collectionFilter)
		registerFilter("DocumentFilter", root.documentCollectionFilter)
		Events.subscribeEvent("ServerConnectionRestored", root.onServerConnectionRestored)
	}

	Component.onDestruction: {
		Events.unSubscribeEvent("ServerConnectionRestored", root.onServerConnectionRestored)
	}

	// A page opened while the connection was lost has nothing to show yet
	function onServerConnectionRestored(){
		if (container.loadErrorMessage !== ""){
			root.loadAgain()
		}
	}

	// Loads what is missing: the commands, the columns and then the elements
	function loadAgain(){
		if (root.commandsController && root.commandsController.getCommandIds().length === 0){
			root.commandsController.getCommands()
		}

		if (internal.headersReceived){
			root.doUpdateGui()
		}
		else if (root.dataController){
			root.dataController.updateModel()
		}
	}

	onCollectionFilterChanged: {
		registerFilter("ComplexFilter", root.collectionFilter)
	}

	onDocumentCollectionFilterChanged: {
		registerFilter("DocumentFilter", root.documentCollectionFilter)
	}

	function registerFilter(filterId, filterModel){
		filterMenu.registeredFilters[filterId] = filterModel
	}

	function setFilterIsEnabled(filterId, enabled){
		filterMenu.setFilterIsEnabled(filterId, enabled)
	}

	function clearAllFilters(beQuiet){
		filterMenu.clearAllFilters(beQuiet)
	}

	function doubleClicked(id, index){
		container.doubleClicked(id, index)
	}
	
	function setAlertPanel(alertPanelComp){
		container.setAlertPanel(alertPanelComp)
	}
	
	function doUpdateGui(){
		container.doUpdateGui();
	}
	
	function doUpdateModel(){
		container.doUpdateModel();
	}
	
	function removeElements(elementIds){
		container.removeElements(elementIds);
	}
	
	function removeElementSet(filter){
		container.removeElementSet(filter);
	}
	
	function restoreObjects(elementIds){
		if (container.dataController){
			container.dataController.restoreObjects(elementIds);
		}
	}
	
	function restoreObjectSet(filter){
		if (container.dataController){
			container.dataController.restoreObjectSet(filter);
		}
	}

	function duplicateElements(elementIds, name){
		if (container.dataController){
			container.dataController.duplicateElements(elementIds, name)
		}
	}
	
	function setElementName(elementId, name){
		container.setElementName(elementId, name);
	}
	
	function setElementDescription(elementId, description){
		container.setElementDescription(elementId, description);
	}
	
	function setElementEnabled(elementId, enabled){
		if (container.dataController){
			container.dataController.setElementEnabled(elementId, enabled);
		}
	}
	
	function onEdit(id, index){
		if (container.commandsDelegate){
			container.commandsDelegate.commandHandle("Edit");
		}
	}

	// Replacing the model resets ListView offsets; restore them after the new model lays out.
	Timer {
		id: restoreTableViewportTimer
		interval: 0
		repeat: false

		property real contentXToRestore: 0
		property real contentYToRestore: 0

		onTriggered: {
			let maxContentX = Math.max(container.table.originX, container.table.contentWidth - container.table.elementsListWidth + container.table.originX)
			let maxContentY = Math.max(container.table.originY, container.table.contentHeight - container.table.elementsList.height + container.table.originY)
			container.table.contentX = Math.min(contentXToRestore, maxContentX)
			container.table.contentY = Math.min(contentYToRestore, maxContentY)
		}
	}
	
	function installItemTagsCell(){
		if (!root.showItemTags || !root.table || !root.table.headers || root.table.headers.getItemsCount() === 0){
			return
		}

		let contents = root.table.columnContentComps
		let headerId = root.itemTagsHeaderId
		if (headerId === "" && root.table.getHeaderIndex("tags") >= 0){
			headerId = "tags"
		}
		if (headerId === ""){
			for (let i = 0; i < root.table.headers.getItemsCount(); i++){
				let candidateId = root.table.getHeaderId(i)
				if (candidateId === "" || candidateId.toLowerCase().endsWith("link")){
					continue
				}

				if (!contents[candidateId] || contents[candidateId] === itemTagsCellComp){
					headerId = candidateId
					break
				}
			}
		}

		if (headerId !== "" && !contents[headerId]){
			root.table.setColumnContentById(headerId, itemTagsCellComp)
		}

		if (root.table.getHeaderIndex("tags") >= 0){
			root.table.setColumnTextFunction("tags", root.getItemTagsText)
		}
	}

	function getItemTagsText(value, rowIndex){
		let tags = itemTagsReader.readTags(root.table.elements, rowIndex)
		let names = []
		for (let i = 0; i < tags.length; i++){
			names.push(tags[i].name)
		}

		return names.join(", ")
	}

	Timer {
		id: itemTagsInstallTimer

		interval: 0
		repeat: false

		onTriggered: {
			root.installItemTagsCell()
		}
	}

	Component {
		id: itemTagsCellComp

		TableCellTagsDelegate {
			tagsRemovable: root.itemTagsRemovable
			tagsExpanded: root.itemTagsExpanded

			onTagRemoveRequested: {
				root.itemTagRemoveRequested(entityId, tagId)
			}
		}
	}

	function getSelectedIds(){
		return container.getSelectedIds()
	}

	// The meta info panel shows the tags of the displayed entity from its row in the table.
	function updateMetaInfoTags(){
		let elements = root.table ? root.table.elements : null
		let rowIndex = root.displayedMetaInfoEntityId !== "" ? itemTagsReader.findRow(elements, root.displayedMetaInfoEntityId) : -1
		let tags = rowIndex >= 0 ? itemTagsReader.readTags(elements, rowIndex) : []
		collectionMetaInfo.tagsData = tags.length > 0 ? JSON.stringify(tags) : ""
	}

	ItemTagsReader {
		id: itemTagsReader
	}

	function refreshMetaInfo(){
		let ids = root.getSelectedIds()
		if (root.dataController && root.visibleMetaInfo && ids && ids.length === 1){
			root.requestObjectMetaInfo(ids[0], false)
		}
	}

	// Serializes getObjectMetaInfo() requests so that a response can always be attributed to the
	// entity it was requested for, rather than to whatever happens to be selected when it arrives.
	function requestObjectMetaInfo(entityId, showLoading){
		if (!root.dataController){
			return
		}

		if (root.pendingMetaInfoEntityId !== ""){
			root.queuedMetaInfoEntityId = String(entityId)
			return
		}

		root.pendingMetaInfoEntityId = String(entityId)
		if (showLoading){
			collectionMetaInfo.startLoading()
		}
		root.dataController.getObjectMetaInfo(entityId)
	}
	
	function hasActiveFilter(){
		return container.hasActiveFilter()
	}
	
	function registerFieldFilterDelegate(filterId, filterDelegateComp){
		container.registerFieldFilterDelegate(filterId, filterDelegateComp)
	}

	function unregisterFieldFilterDelegate(filterId){
		container.filterMenu.removeFieldFilterDelegate(filterId)
	}

	function setFilterDependency(filterId, dependsOnFilterId){
		container.setFilterDependency(filterId, dependsOnFilterId)
	}

	function registerMetaInfoViewDelegate(metaInfoId, viewComp){
		metaInfoView.registerViewDelegate(metaInfoId, viewComp)
	}

	Connections {
		target: container.commandsController;
		
		function onCommandsChanged(){
			if (root.commandsDelegate){
				root.commandsDelegate.setupContextMenu();
			}
		}
	}
	
	Connections {
		target: container;
		
		function onSelectedIndexChanged(index){
			root.selectedIndexChanged(index);
		}
		
		function onElementsChanged(){
			root.elementsChanged();
		}
		
		function onHeadersChanged(){
			root.headersChanged();

			// After the consumers have put their own column content in place.
			itemTagsInstallTimer.restart();
		}

		function onTableDecoratorChanged(){
			root.tableDecoratorChanged()
		}
		
		function onSelectionChanged(ids, indexes){
			root.selectionChanged(ids, indexes);

			root.selectedSingleId = ids.length === 1 ? String(ids[0]) : "";

			if (root.visibleMetaInfo && ids.length === 1){
				root.requestObjectMetaInfo(ids[0], true)
			}

			collectionMetaInfo.contentVisible = ids.length === 1;
			additionalInformation.visible = root.visibleMetaInfo && ids.length === 0;
		}
		
		function onRightButtonMouseClicked(mouseX, mouseY){
			root.rightButtonMouseClicked(mouseX, mouseY)
		}
	}
	
	CollectionViewBase {
		id: container;

		anchors.top: parent.top;
		anchors.bottom: parent.bottom;
		anchors.left: parent.left;
		anchors.right: parent.right;

		viewContentRightMargin: collectionMetaInfo.width

		headerRightClickEnabled: root.headerRightClickEnabled;
		commandsPanelVisible: root.commandsPanelVisible;
		
		onTableViewParamsAccepted: {
			root.tableViewParamsAccepted();
		}
		
		commandsDelegateComp: Component {
			CollectionViewCommandsDelegateBase {
				collectionView: container;
			}
		}
		
		onCheckedItemsChanged: {
			root.checkedItemsChanged();
		}
		onCommandActivated: {
			root.commandActivated(commandId)
		}
		Connections {
			target: container.dataController;
			
			function onBeginUpdate(){
				internal.startUpdate()
			}

			function onEndUpdate(){
				container.updating = false;
				container.contentLoaded = true;

				loadingIndicatorDelayTimer.stop()
				container.loading.stop();

				if(root.visibleMetaInfo ){
					let ids = container.selectionManager.selectedIds
					root.selectedSingleId = ids.length === 1 ? String(ids[0]) : "";
					if (ids.length === 1){
						root.requestObjectMetaInfo(ids[0], true)
					}
					collectionMetaInfo.contentVisible = ids.length === 1;
					additionalInformation.visible = root.visibleMetaInfo && ids.length === 0;
				}
			}

			function onLoadFailed(message){
				container.loadErrorMessage = message;
			}

			function onElementsRemoved(elementIds){
				container.selectionManager.deselect(elementIds)
				container.table.resetSelection()
			}

			function onElementSetRemoved(){
				container.selectionManager.clear()
				container.table.resetSelection()
			}

			function onObjectMetaInfoReceived(metaInfoData){
				root.displayedMetaInfoEntityId = root.pendingMetaInfoEntityId
				root.pendingMetaInfoEntityId = ""

				collectionMetaInfo.elementMetaInfo = metaInfoData
				root.updateMetaInfoTags()
				collectionMetaInfo.stopLoading()

				if (root.queuedMetaInfoEntityId !== ""){
					let nextEntityId = root.queuedMetaInfoEntityId
					root.queuedMetaInfoEntityId = ""
					root.requestObjectMetaInfo(nextEntityId, true)
				}
			}

			function onObjectMetaInfoReceiveFailed(message){
				root.pendingMetaInfoEntityId = ""
				collectionMetaInfo.stopLoading()

				if (root.queuedMetaInfoEntityId !== ""){
					let nextEntityId = root.queuedMetaInfoEntityId
					root.queuedMetaInfoEntityId = ""
					root.requestObjectMetaInfo(nextEntityId, true)
				}
			}
			
			function onHeadersReceived(headers){
				internal.headersReceived = true
				container.table.headers = headers

				let filteringIds = []
				for (let i = 0; i < headers.getItemsCount(); ++i){
					let headerInfo = headers.get(i).item
					if (headerInfo.m_filterable){
						filteringIds.push(headerInfo.m_id)
					}
				}

				container.collectionFilter.setFilteringInfoIds(filteringIds)

				if (root.loadingDataAfterHeadersReceived){
					container.doUpdateGui()
				}
				else{
					container.updating = false;
					loadingIndicatorDelayTimer.stop()
					container.loading.stop();
				}
			}

			function onElementsReceived(elements){
				let previousElements = container.table.elements;
				let sameModel = previousElements === elements;
				let preserveViewport = !sameModel && previousElements && elements;
				if (preserveViewport && !restoreTableViewportTimer.running){
					restoreTableViewportTimer.contentXToRestore = container.table.contentX
					restoreTableViewportTimer.contentYToRestore = container.table.contentY
				}
				container.table.elements = elements;
				if (sameModel){
					container.table.restoreSelection();
					container.table.refreshVisibleRows();
				}
				else if (preserveViewport){
					restoreTableViewportTimer.restart()
				}
			}

			function onNotificationModelChanged(){
				if (!container.dataController){
					return;
				}
				
				let notificationModel = container.dataController.notificationModel;
				if (!notificationModel){
					container.pagination.countAllElements = 0
					container.pagination.pagesSize = 1
					return
				}
				
				if (notificationModel.containsKey("totalCount")){
					let totalCount = notificationModel.getData("totalCount")
					container.pagination.countAllElements = totalCount;
				}
				
				if (notificationModel.containsKey("pagesCount")){
					let pagesCount = notificationModel.getData("pagesCount")
					container.pagination.pagesSize = pagesCount;
				}
			}
		}

		Timer {
			id: loadingIndicatorDelayTimer
			// Zero before the first load so the indicator appears at once, but only on
			// the next tick - the view may still be unsized while the request goes out.
			interval: container.contentLoaded ? root.loadingIndicatorDelay : 0
			repeat: false

			onTriggered: {
				container.loading.start()
			}
		}
		
		QtObject {
			id: internal;
			property bool updateGuiRequired: false
			property bool headersReceived: false

			function startUpdate(){
				container.updating = true;
				container.loadErrorMessage = "";

				loadingIndicatorDelayTimer.restart()
			}
		}
		
		Component.onCompleted: {
			if (dataControllerComp){
				dataController = dataControllerComp.createObject(container);
			}

			// It asks for the headers while it is created, before this view hears of it
			if (dataController && dataController.isUpdating === true){
				internal.startUpdate()
			}
		}

		onRightButtonMouseClicked: {
			openPopupMenu(mouseX, mouseY);
		}

		onRetryRequested: {
			root.loadAgain()
		}
		
		onDoubleClicked: {
			root.onEdit(id, index)
		}

		onVisibleChanged: {
			if (visible && internal.updateGuiRequired){
				doUpdateGui()
				internal.updateGuiRequired = false
			}
		}

		ParamsSetController {
			id: paramsSetController
		}

		Component {
			id: paramsSetComp
			ParamsSet {
			}
		}

		function doUpdateGui(){
			// The headers reply loads the elements anyway; an earlier request would be thrown away.
			if (root.loadingDataAfterHeadersReceived && !internal.headersReceived){
				return
			}

			if (!root.backgroundUpdatesEnabled && !visible){
				internal.updateGuiRequired = true
				return
			}

			let count = -1;
			let offset = 0;

			if (hasPagination){
				count = pagination.countElements;
				offset = pagination.currentIndex * count;
			}

			if (dataController){
				let documentFilter = null
				if (documentCollectionFilter && !documentCollectionFilter.isEmpty()){
					documentFilter = documentCollectionFilter
				}

				let paramsSet = paramsSetComp.createObject(this)
				paramsSetController.paramsSet = paramsSet

				for (let filterKey in root.filterMenu.registeredFilters){
					if (root.filterMenu.enabledFilters[filterKey]){
						let filterModel = root.filterMenu.registeredFilters[filterKey]
						if (filterModel){
							paramsSetController.addParam(filterKey, filterKey, "", "", filterModel.toJson())
						}
					}
				}

				dataController.updateElements(count, offset, paramsSet);
				paramsSetController.paramsSet.destroy()
			}
		}
		
		function openPopupMenu(x, y){
			rowMenuModel.clear();

			if (container.commandsDelegate){
				let contextMenuModel = container.commandsDelegate.getContextMenuModel();
				for (let i = 0; i < contextMenuModel.getItemsCount(); i++){
					let index = rowMenuModel.insertNewItem();
					rowMenuModel.copyItemDataFromModel(index, contextMenuModel, i);
				}
			}

			let parameters = {"model": rowMenuModel};
			if (container.cellSelectionEnabled){
				container.addCopyCommands(rowMenuModel);
				parameters["shownItemsCount"] = rowMenuModel.getItemsCount();
				parameters["itemWidth"] = container.copyMenuWidth;
			}

			let count = rowMenuModel.getItemsCount();
			if (count > 0){
				let offset = 30 * count;
				parameters["x"] = x;
				parameters["y"] = Math.max(0, y - offset);
				ModalDialogManager.openDialog(popupMenuDialog, parameters);
			}
		}

		// The commands of the delegate, which products replace, and the copying the view adds to them
		TreeItemModel {
			id: rowMenuModel;
		}
		
		function removeElements(elementIds){
			if (container.dataController){
				return container.dataController.removeElements(elementIds);
			}
		}
		
		function removeElementSet(filter){
			if (container.dataController){
				return container.dataController.removeElementSet(filter);
			}
		}
		
		function setElementName(elementId, name){
			if (container.dataController){
				container.dataController.setElementName(elementId, name);
			}
		}
		
		function setElementDescription(elementId, description){
			if (container.dataController){
				container.dataController.setElementDescription(elementId, description);
			}
		}
		
		Component {
			id: popupMenuDialog;
			
			PopupMenuDialog {
				onFinished: {
					if (commandId !== "" && !container.handleCopyCommand(commandId)){
						container.commandsDelegate.commandHandle(commandId);
					}
				}
			}
		}
	}
	
	Rectangle {
		id: metaInfoSeparator;

		anchors.right: collectionMetaInfo.left;
		anchors.top: parent.top;
		anchors.topMargin: container.viewContentY
		anchors.bottom: parent.bottom;

		width: 1;
		color: Style.borderColor;
		opacity: 0.5;

		visible: root.visibleMetaInfo;
	}

	MetaInfo {
		id: collectionMetaInfo;

		anchors.top: parent.top;
		anchors.topMargin: container.viewContentY
		anchors.right: parent.right;

		width: visible ? root.metaInfoWidth : 0;
		height: Math.max(0, parent.height - container.viewContentY);

		visible: root.visibleMetaInfo;
		tagsRemovable: root.itemTagsRemovable && root.displayedMetaInfoEntityId !== "" && root.displayedMetaInfoEntityId === root.selectedSingleId;

		onTagRemoveRequested: {
			if (root.displayedMetaInfoEntityId !== "" && root.displayedMetaInfoEntityId === root.selectedSingleId){
				root.itemTagRemoveRequested(root.displayedMetaInfoEntityId, tagId)
			}
		}
	}

	Rectangle {
		id: additionalInformation;
		
		anchors.fill: collectionMetaInfo;
		anchors.margins: Style.marginM;
		
		color: collectionMetaInfo.color;
		
		visible: root.visibleMetaInfo;
		
		Text {
			id: valueText;
			
			anchors.fill: parent;
			
			font.family: Style.fontFamily;
			font.pixelSize: Style.fontSizeM;
			
			wrapMode: Text.WordWrap;
			color: Style.textColor;
			
			text: qsTr("Select an item to view additional information");
		}
	}

	DialogManagerView{
		id: localView
		anchors.fill: parent
		z: 1000
		isMainView:false
	}
}


