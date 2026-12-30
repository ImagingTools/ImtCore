import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcolgui 1.0
import imtcontrols 1.0 as ImtControls
import imtcontrols 1.0
import Qt.labs.platform 1.1

ViewCommandsDelegateBase {
	id: collectionViewCommandsDelegate;

	property Item collectionView: null;

	property string descriptionFieldId: "description";
	property string collectionId: collectionView  ? collectionView.collectionId : "";

	property string removeDialogTitle: qsTr("Deleting a selected element");
	// Empty: the question names the selected object or gives the count
	property string removeMessage: "";
	property string removeNameFieldId: "name";
	// What else happens on removal, shown under the question
	property string removeConsequenceText: "";

	property TreeItemModel contextMenuModel: TreeItemModel {}

	property bool loadingInParts: false;

	property alias renameDialogComp: renameDialog;
	property alias removeDialogComp: removeDialog;
	property alias importFileDialog: importFileDialog_;
	property alias exportFileDialog: fileDialogSave;
	property alias setDescriptionDialogComp: setDescriptionDialog;
	
	property int exportContextMenuWidth: Style.sizeHintXS

	property string importObjectTypeId;

	// Edit opens one document per selected row; every open document costs its editor and data, so a large selection is refused.
	property int maxOpenDocumentsCount: 5;

	property bool canRename: false;
	property bool canSetDescription: false;
	property bool showingDisableObjects: false;

	property var importDialogMimeTypes: []
	property var exportDialogMimeTypes: []
	property var exportContextMenuItems: []

	signal renamed(string id, string newName);
	signal descriptionSetted(string id, string description);
	signal removed(string id);
	signal selectionChanged(var selectedIds, var selectedIndexes)
	signal beginImport(string fileName, string filePath, real fileSize);
	signal exportFinished()

	Component.onDestruction: {
		if (collectionViewCommandsDelegate.collectionView){
			Events.unSubscribeAllFromSlot(collectionViewCommandsDelegate.commandHandle);
		}
	}

	onCollectionViewChanged: {
		if (collectionView){
			commandsControllerConn.target = collectionView.commandsController
			collectionConnections.target = collectionView;
			elementsConnections.target = collectionView.table;

			if (collectionView.dataController){
				controllerConnections.target = collectionView.dataController;
			}
		}
	}

	ListModel {
		id: extensionModel;
	}

	// After the table has restored its selection for the received rows
	Timer {
		id: commandsStateTimer
		interval: 0
		onTriggered: {
			if (collectionViewCommandsDelegate.collectionView && collectionViewCommandsDelegate.collectionView.table){
				collectionViewCommandsDelegate.updateItemSelection(collectionViewCommandsDelegate.collectionView.table.getSelectedIndexes())
			}
		}
	}
	
	Connections {
		target: collectionViewCommandsDelegate.collectionView ? collectionViewCommandsDelegate.collectionView.documentCollectionFilter : null
		
		function onFilterChanged(){
			let documentFilter = collectionViewCommandsDelegate.collectionView.documentCollectionFilter
			collectionViewCommandsDelegate.showingDisableObjects = documentFilter.containsState(documentFilter.s_disabledState)
		}
	}

	Connections {
		id: commandsControllerConn;
		target: null

		function onCommandsChanged(){
			collectionViewCommandsDelegate.setupContextMenu();
		}
	}

	Connections {
		id: collectionConnections;
		target: null

		function onSelectionChanged(selectedIds, selectedIndexes){
			collectionViewCommandsDelegate.updateItemSelection(selectedIndexes);

			collectionViewCommandsDelegate.selectionChanged(selectedIds, selectedIndexes);
		}

		function onDataControllerChanged(){
			controllerConnections.target = collectionViewCommandsDelegate.collectionView.dataController;
		}
	}

	Connections {
		id: elementsConnections;
		target: null

		function onElementsChanged(){
			let indexes = collectionViewCommandsDelegate.collectionView.table.getSelectedIndexes();
			collectionViewCommandsDelegate.updateItemSelection(indexes);
		}
	}

	Connections {
		id: controllerConnections;
		target: null

		// A refresh of the same rows refills the model in place: the table sees no new elements, the row values changed
		function onElementsReceived(elements){
			commandsStateTimer.restart()
		}

		function onImported(objectId){
			PopupManager.addSuccessMessage(qsTr("The object has been successfully imported"), true);
		}

		function onExported(name, data){
			if (Qt.platform.os == "web"){
				exportFileIO.source = name;
			}

			exportFileIO.write(Functions.decodeBase64(data));

			collectionViewCommandsDelegate.exportFinished()
		}
	}

	function setupExtensionsModel(){
		extensionModel.clear();

		for (let i = 0; i < fileDialogSave.mimeTypes.length; i++){
			let mimeType = fileDialogSave.mimeTypes[i];
			let name = "";

			if (i < exportContextMenuItems.length){
				name = exportContextMenuItems[i];
			}

			if (name === "" && i < fileDialogSave.nameFilters.length){
				name = fileDialogSave.nameFilters[i];
			}

			if (name === ""){
				name = mimeType;
			}

			extensionModel.append({"id": mimeType, "name": name})
		}
	}

	function getContextMenuModel(){
		let canChange = !hasViewOnlySelection()
		for (let i = 0; i < contextMenuModel.getItemsCount(); i++){
			let commandId = contextMenuModel.getData("id", i)
			if (commandId === "Rename" || commandId === "SetDescription"){
				contextMenuModel.setData("isEnabled", canChange, i)
			}
		}

		return collectionViewCommandsDelegate.contextMenuModel;
	}

	function updateItemSelection(selectedItems){
		if (collectionViewCommandsDelegate.collectionView && collectionViewCommandsDelegate.collectionView.commandsController){
			let commandsController = collectionViewCommandsDelegate.collectionView.commandsController;
			let elementsModel = collectionView.table.elements;

			updateStateBaseCommands(selectedItems, commandsController, elementsModel);
			updateStateCustomCommands(selectedItems, commandsController, elementsModel);
		}
	}

	// Number of selected rows with one of the access levels (collections with document sharing or transfer only)
	function selectionCountWithAccess(selection, elementsModel, accessLevels){
		let count = 0
		for (let i = 0; i < selection.length; i++){
			if (elementsModel && elementsModel.containsKey("sharingAccess", selection[i])){
				let accessLevel = String(elementsModel.getData("sharingAccess", selection[i]))
				if (accessLevels.indexOf(accessLevel) >= 0){
					count++
				}
			}
		}

		return count
	}

	// Number of selected rows the user does not own: shared with the organization by another one, or system documents
	// of a user who is not the superuser
	function receivedSelectionCount(selection, elementsModel){
		return selectionCountWithAccess(selection, elementsModel, ["View", "Edit"])
	}

	// The user may open such documents, but not rename or describe them
	function hasViewOnlySelection(){
		let table = collectionView.table

		return selectionCountWithAccess(table.getSelectedIndexes(), table.elements, ["View"]) > 0
	}

	function updateStateBaseCommands(selection, commandsController, elementsModel){
		if(commandsController){
			let hasReceived = receivedSelectionCount(selection, elementsModel) > 0

			// State commands
			commandsController.setCommandIsEnabled("New", !showingDisableObjects);
			commandsController.setCommandIsEnabled("Import", !showingDisableObjects);
			commandsController.setCommandIsEnabled("Remove", selection.length > 0 && !showingDisableObjects && !hasReceived);
			commandsController.setCommandIsEnabled("Share", selection.length > 0 && !showingDisableObjects && !hasReceived);
			commandsController.setCommandIsEnabled("Transfer", selection.length > 0 && !showingDisableObjects && !hasReceived);
			commandsController.setCommandIsEnabled("RemoveAll", !showingDisableObjects);
			commandsController.setCommandIsEnabled("Edit", selection.length > 0 && !showingDisableObjects);
			commandsController.setCommandIsEnabled("Export", selection.length === 1 && !showingDisableObjects);
			commandsController.setCommandIsEnabled("Revision", selection.length === 1 && !showingDisableObjects);
			commandsController.setCommandIsEnabled("Restore", selection.length > 0 && showingDisableObjects);
			commandsController.setCommandIsEnabled("RestoreAll", showingDisableObjects);
			commandsController.setCommandIsEnabled("Duplicate", selection.length > 0 && !showingDisableObjects);
		}
	}

	function updateStateCustomCommands(selection, commandsController, elementsModel){}

	function setupContextMenu(){
		let commandsController = collectionView.commandsController;
		if (commandsController){
			contextMenuModel.clear();
			
			if (showingDisableObjects){
				return
			}

			let canEdit = commandsController.commandExists("Edit");
			let canRemove = commandsController.commandExists("Remove");
			let canDuplicate = commandsController.commandExists("Duplicate");

			if (canDuplicate){
				let index = contextMenuModel.insertNewItem();

				contextMenuModel.setData("id", "Duplicate", index);
				contextMenuModel.setData("name", qsTr("Duplicate"), index);
				contextMenuModel.setData("icon", "Icons/Duplicate", index);
			}

			if (canEdit){
				let index = contextMenuModel.insertNewItem();

				contextMenuModel.setData("id", "Edit", index);
				contextMenuModel.setData("name", qsTr("Edit"), index);
				contextMenuModel.setData("icon", "Icons/Edit", index);
			}

			if (canRemove){
				let index = contextMenuModel.insertNewItem();

				contextMenuModel.setData("id", "Remove", index);
				contextMenuModel.setData("name", qsTr("Remove"), index);
				contextMenuModel.setData("icon", "Icons/Delete", index);
			}

			if (canEdit){
				if (canRename){
					let index = contextMenuModel.insertNewItem();

					contextMenuModel.setData("id", "Rename", index);
					contextMenuModel.setData("name", qsTr("Rename"), index);
					contextMenuModel.setData("icon", "", index);
				}

				if (canSetDescription){
					let index = contextMenuModel.insertNewItem();

					contextMenuModel.setData("id", "SetDescription", index);
					contextMenuModel.setData("name", qsTr("Set Description"), index);
					contextMenuModel.setData("icon", "", index);
				}
			}

			contextMenuModel.refresh();
		}
	}

	Component {
		id: extensionsPopupMenuDialog;

		PopupMenuDialog {
			itemWidth: collectionViewCommandsDelegate.exportContextMenuWidth;
			hiddenBackground: false
			onFinished: {
				if (index >= 0){
					fileDialogSave.fileExt = collectionViewCommandsDelegate.getExtensionFromNameFilter(fileDialogSave.nameFilters, index);
					fileDialogSave.open();
				}
			}
		}
	}

	// for reimplemented
	function onEdit(){
	}

	function onImport(){
		importFileDialog_.open();
	}

	function onExport(params){
		if (Qt.platform.os == "web"){
			setupExtensionsModel();

			if (extensionModel.count === 1){
				fileDialogSave.fileExt = collectionViewCommandsDelegate.getExtensionFromNameFilter(fileDialogSave.nameFilters, 0);

				fileDialogSave.open();
			}
			else{
				let target = params["target"]
				let view = collectionViewCommandsDelegate.collectionView
				let point = target.mapToItem(null, 0, target.height)

				// Under the button, but not over the right edge of the view
				let maxX = view.mapToItem(null, view.width, 0).x - collectionViewCommandsDelegate.exportContextMenuWidth

				ModalDialogManager.openDialog(extensionsPopupMenuDialog, {"x": Math.min(point.x, maxX), "y": point.y, "model": extensionModel});
			}
		}
		else{
			fileDialogSave.open();
		}
	}

	function onRevision(){
	}
	
	function onRestore(params){
		ModalDialogManager.openDialog(restoreObjectDialog, {});
	}
	
	function onRestoreAll(params){
		if (!collectionView){
			console.error("Unable to restore all elements. CollectionView reference is invalid")
			return
		}

		let message = ""
		if (collectionView.hasActiveFilter()){
			message = qsTr("Restore all items with the current filter?")
		}
		else{
			message = qsTr("Restore all data from this collection?")
		}

		ModalDialogManager.openDialog(restoreAllDialogComp, {message: message});
	}

	function onDuplicate(params){
		let elementIds = collectionViewCommandsDelegate.collectionView.getSelectedIds()
		if (elementIds.length === 1){
			ModalDialogManager.openDialog(duplicateNameDialog, {})
		}
		else{
			collectionViewCommandsDelegate.collectionView.duplicateElements(elementIds, "")
		}
	}

	// importObject(typeId, name, description, b64encoded, ext, additionalParamsObj) - signature in dataController
	function onImportDialogResult(name, fileData, mimeType){
		if (collectionView && collectionView.dataController){
			collectionView.dataController.importObject(importObjectTypeId, name, "", fileData, mimeType);
		}
	}

	// exportObject(objectId, extension, additionalParamsObj) - signature in dataController
	function onExportDialogResult(objectId, mimeType){
		if (collectionView && collectionView.dataController){
			collectionView.dataController.exportObject(objectId, mimeType);
		}
	}

	function reportUnsupportedFile(nameFilters){
		PopupManager.addErrorMessage(qsTr("This type of file cannot be imported. Choose one of: %1").arg(nameFilters.join(", ")), true);
	}

	function getDialogNameFilterIndex(nameFilters, fileExt){
		for (let i = 0; i < nameFilters.length; i++){
			let nameFilter = nameFilters[i];
			let filterExt = nameFilter.split("*.")[1].split(")")[0];
			if (filterExt === fileExt){
				return i;
			}
		}

		return -1;
	}

	function getExtensionFromNameFilter(nameFilters, index){
		let nameFilter = nameFilters[index];

		let filterExt = nameFilter.split("*.")[1].split(")")[0];
		return filterExt;
	}

	FileDialog {
		id: importFileDialog_
		title: qsTr("Import file")
		fileMode: FileDialog.OpenFile
		nameFilters: ["All files (*)"]

		property var mimeTypes: collectionViewCommandsDelegate.importDialogMimeTypes;

		onAccepted: {
			let filePath;
			let fileSize = 0;
			if (Qt.platform.os == "web"){
				filePath = importFileDialog_.file.toString()
				fileSize = filePath.size;
			}
			else {
				filePath = importFileDialog_.file.toString()
			}

			filePath = filePath.replace('file:///', '')

			let mimeType = ""
			if (Qt.platform.os == "web"){
				let fileName = filePath.name
				let fileNameWithExt = fileName;
				let data = filePath.name.split('.')
				let ext = "";
				if (data.length > 0){
					ext = data[data.length -1]
					fileName = data[0]
					for(let i = 1; i < (data.length - 1); i++){
						fileName += "." + data[i]
					}
				}
				if (!collectionViewCommandsDelegate.loadingInParts){
					let reader = new FileReader()

					reader.readAsDataURL(filePath)

					reader.onload = function(){
						let encodedContentWithHeader = reader.result
						let encodedContent = encodedContentWithHeader.replace(/^.{0,}base64,/, '')

						let index = collectionViewCommandsDelegate.getDialogNameFilterIndex(importFileDialog_.nameFilters, ext)
						if (index < 0){
							collectionViewCommandsDelegate.reportUnsupportedFile(importFileDialog_.nameFilters);
							return;
						}

						mimeType = mimeTypes[index]

						collectionViewCommandsDelegate.onImportDialogResult(fileName, encodedContent, mimeType);
					}.bind(this)

				}
				else {
					collectionViewCommandsDelegate.beginImport(fileNameWithExt, filePath, fileSize);
				}
			}//web
			else {
				let fileName = filePath
				let fileNameWithExt = fileName;
				let ext = "";
				let parts = filePath.split('/')
				if (parts.length > 0){
					fileNameWithExt = parts[parts.length - 1];
					let data = parts[parts.length - 1].split('.')
					if (data.length > 0){
						ext = data[data.length - 1]
						fileName = data[0]
						for(let i = 1; i < (data.length - 1); i++){
							fileName += "." + data[i]
						}
					}
				}
				if(!collectionViewCommandsDelegate.loadingInParts){
					fileIO.source = filePath
					let fileData = fileIO.read()
					fileSize = fileData.length;
					let encodedData = Qt.btoa(fileData);
					let index = collectionViewCommandsDelegate.getDialogNameFilterIndex(importFileDialog_.nameFilters, ext)
					if (index < 0){
						collectionViewCommandsDelegate.reportUnsupportedFile(importFileDialog_.nameFilters);
						return;
					}
					mimeType = mimeTypes[index]
					collectionViewCommandsDelegate.onImportDialogResult(fileName, encodedData, mimeType);
				}
				else {
					fileIO.source = filePath
					fileSize = fileIO.size()
					collectionViewCommandsDelegate.beginImport(fileNameWithExt, filePath, fileSize)
				}
			}
		}//onAccepted

		FileIO {
			id: fileIO
		}
	}

	function getFormatFromMimeType(mimeType){
		return mimeType.split('/').pop();
	}

	FileDialog {
		id: fileDialogSave;
		title: qsTr("Save file");
		nameFilters: ["All files (*)"];
		fileMode: FileDialog.SaveFile;
		currentFile: "Default";
		property string fileExt;
		property var mimeTypes: collectionViewCommandsDelegate.exportDialogMimeTypes;

		onAccepted: {
			let mimeType = ""
			if (Qt.platform.os == "web"){
				exportFileIO.source = fileDialogSave.currentFile;

				let index = collectionViewCommandsDelegate.getDialogNameFilterIndex(fileDialogSave.nameFilters, fileDialogSave.fileExt)
				if (index < 0){
					console.error("Extension not found in name filters");
					return;
				}

				mimeType = mimeTypes[index]
			}
			else{
				let filePath = fileDialogSave.file.toString();
				let extension = filePath.substring(filePath.lastIndexOf('.') + 1);
				fileDialogSave.fileExt = extension;

				filePath = filePath.replace('file:///', '')
				exportFileIO.source = filePath;

				let index = collectionViewCommandsDelegate.getDialogNameFilterIndex(fileDialogSave.nameFilters, fileDialogSave.fileExt)
				if (index < 0){
					console.error("Extension not found in name filters");
					return;
				}

				mimeType = mimeTypes[index]
			}

			let indexes = collectionViewCommandsDelegate.collectionView.table.getSelectedIndexes();
			if (indexes.length > 0){
				let index = indexes[0];
				let selectedId = collectionViewCommandsDelegate.collectionView.table.elements.getData("id", index);
				if (selectedId !== ""){
					collectionViewCommandsDelegate.onExportDialogResult(selectedId, mimeType);
				}
			}
		}

		FileIO {
			id: exportFileIO
		}
	}

	// The question is taken when the dialog opens: it names the selection of that moment
	function onRemove(params){
		ModalDialogManager.openDialog(removeDialog, {"message": collectionViewCommandsDelegate.getRemoveMessage()});
	}

	function getRemoveQuestion(){
		if (collectionViewCommandsDelegate.removeMessage !== ""){
			return collectionViewCommandsDelegate.removeMessage;
		}

		if (!collectionViewCommandsDelegate.collectionView){
			return qsTr("Delete the selected item?");
		}

		let indexes = collectionViewCommandsDelegate.collectionView.table.getSelectedIndexes();
		if (indexes.length > 1){
			return qsTr("Delete the selected items (%1)?").arg(indexes.length);
		}

		let elements = collectionViewCommandsDelegate.collectionView.table.elements;
		let fieldId = collectionViewCommandsDelegate.removeNameFieldId;
		if (indexes.length === 1 && elements && elements.containsKey(fieldId, indexes[0])){
			let name = String(elements.getData(fieldId, indexes[0]));
			if (name !== ""){
				return qsTr("Delete \"%1\"?").arg(name);
			}
		}

		return qsTr("Delete the selected item?");
	}

	function getRemoveMessage(){
		let question = collectionViewCommandsDelegate.getRemoveQuestion();
		if (collectionViewCommandsDelegate.removeConsequenceText === ""){
			return question;
		}

		return question + "\n\n" + collectionViewCommandsDelegate.removeConsequenceText;
	}

	function onRemoveAll(){
		if (!collectionView){
			console.error("Unable to remove all elements. CollectionView reference is invalid")
			return
		}

		let message = ""
		if (collectionView.hasActiveFilter()){
			message = qsTr("Delete all items with the current filter?")
		}
		else{
			message = qsTr("Delete all data from this collection?")
		}

		ModalDialogManager.openDialog(removeAllDialogComp, {message: message});
	}

	function onNew(){}

	function onRename(){
		let indexes = collectionView.table.getSelectedIndexes();
		if (indexes.length > 0){
			let selectedName = collectionView.table.elements.getData("name", indexes[0]);
			ModalDialogManager.openDialog(renameDialog, {"message": qsTr("Please enter the name of the document:"), "inputValue": selectedName});
		}
	}

	function onSetDescription(){
		let elements = collectionView.table.elements;

		let indexes = collectionView.table.getSelectedIndexes();
		if (indexes.length > 0){
			let selectedDescription = "";

			if (elements.containsKey(descriptionFieldId, indexes[0])){
				selectedDescription = elements.getData(descriptionFieldId, indexes[0]);
			}

			ModalDialogManager.openDialog(setDescriptionDialog, {"message": qsTr("Please enter the description of the document:"), "inputValue": selectedDescription});
		}
	}

	function commandHandle(commandId, params){
		console.log("CollectionViewCommandsDelegateBase commandHandle", commandId, params);

		if (!collectionView){
			return;
		}

		let commandsController = collectionView.commandsController;
		if (!commandsController){
			return;
		}

		let commandIsEnabled = commandsController.commandIsEnabled(commandId);
		if (commandIsEnabled){
			if (commandId === "New"){
				onNew(params);
			}
			else if (commandId === "Remove"){
				onRemove(params);
			}
			else if (commandId === "RemoveAll"){
				onRemoveAll(params);
			}
			else if (commandId === "Edit"){
				if (collectionView.table.getSelectedIndexes().length > maxOpenDocumentsCount){
					PopupManager.addWarningMessage(qsTr("No more than %1 documents can be opened at once").arg(maxOpenDocumentsCount), true);
				}
				else{
					onEdit(params);
				}
			}
			else if (commandId === "Import"){
				onImport(params);
			}
			else if (commandId === "Export"){
				onExport(params);
			}
			else if (commandId === "Revision"){
				onRevision(params);
			}
			else if (commandId === "Restore"){
				onRestore(params);
			}
			else if (commandId === "RestoreAll"){
				onRestoreAll(params);
			}
			else if (commandId === "Duplicate"){
				onDuplicate(params);
			}
		}

		let editIsEnabled = commandsController.commandIsEnabled("Edit");
		if (editIsEnabled && !hasViewOnlySelection()){
			if (commandId === "Rename"){
				onRename(params);
			}
			else if (commandId === "SetDescription"){
				onSetDescription(params);
			}
		}

		commandActivated(commandId);
	}

	Component {
		id: errorDialog;
		ImtControls.ErrorDialog {
		}
	}
	
	Component {
		id: restoreObjectDialog;
		ImtControls.MessageDialog {
			width: Style.sizeHintM;
			title: qsTr("Restoring an objects")
			message: qsTr("Restore the selected objects?")
			onFinished: {
				if (!collectionViewCommandsDelegate.collectionView){
					return
				}

				if (buttonId == Enums.yes){
					let elementIds = collectionViewCommandsDelegate.collectionView.getSelectedIds()
					collectionViewCommandsDelegate.collectionView.restoreObjects(elementIds)
				}

				collectionViewCommandsDelegate.collectionView.table.forceActiveFocus();
			}
		}
	}

	Component {
		id: setDescriptionDialog;

		ImtControls.InputDialog {
			width: Style.sizeHintXS;
			title: qsTr("Set description");
			placeHolderText: qsTr("Enter the description")
			onFinished: {
				if (buttonId == Enums.ok){
					let indexes = collectionViewCommandsDelegate.collectionView.table.getSelectedIndexes();
					if (indexes.length >= 0){
						let index = indexes[0];
						let selectedId = collectionViewCommandsDelegate.collectionView.table.elements.getData("id", index)
						collectionViewCommandsDelegate.collectionView.setElementDescription(selectedId, inputValue)
					}
				}

				if (collectionViewCommandsDelegate.collectionView){
					collectionViewCommandsDelegate.collectionView.table.forceActiveFocus();
				}
			}
		}
	}

	Component {
		id: duplicateNameDialog
		ImtControls.InputDialog {
			width: Style.sizeHintXS;
			title: qsTr("Duplicate Name");
			placeHolderText: qsTr("Enter the duplicate name")
			selectTextOnStart: true
			onFinished: {
				if (buttonId == Enums.ok){
					let elementIds = collectionViewCommandsDelegate.collectionView.getSelectedIds()
					console.log("elementIds", elementIds)
					if (elementIds.length !== 1){
						return
					}

					collectionViewCommandsDelegate.collectionView.duplicateElements(elementIds, inputValue)
				}
			}
		}
	}

	Component {
		id: renameDialog;
		ImtControls.InputDialog {
			width: Style.sizeHintXS;
			title: qsTr("Rename document");
			placeHolderText: qsTr("Enter the name")
			selectTextOnStart: true
			onFinished: {
				if (buttonId == Enums.ok){
					let indexes = collectionViewCommandsDelegate.collectionView.table.getSelectedIndexes();
					if (indexes.length >= 0){
						let index = indexes[0];
						let selectedId = collectionViewCommandsDelegate.collectionView.table.elements.getData("id", index)
						collectionViewCommandsDelegate.collectionView.setElementName(selectedId, inputValue)
					}
				}

				if (collectionViewCommandsDelegate.collectionView){
					collectionViewCommandsDelegate.collectionView.table.forceActiveFocus();
				}
			}
		}
	}

	Component {
		id: removeDialog;
		ImtControls.MessageDialog {
			width: Style.sizeHintM;
			destructive: true;
			title: collectionViewCommandsDelegate.removeDialogTitle;
			message: collectionViewCommandsDelegate.removeMessage;
			onFinished: {
				if (buttonId == Enums.yes){
					let elementIds = collectionViewCommandsDelegate.collectionView.getSelectedIds()
					collectionViewCommandsDelegate.collectionView.removeElements(elementIds)
				}

				if (collectionViewCommandsDelegate.collectionView){
					collectionViewCommandsDelegate.collectionView.table.forceActiveFocus();
				}
			}
		}
	}
	
	Component {
		id: removeAllDialogComp
		ImtControls.MessageDialog {
			width: Style.sizeHintM;
			destructive: true;
			title: qsTr("Deleting elements");
			onFinished: {
				let collectionView = collectionViewCommandsDelegate.collectionView
				if (!collectionView){
					return
				}

				if (buttonId == Enums.yes){
					if (collectionView.hasActiveFilter()){
						collectionView.removeElementSet(collectionView.collectionFilter)
					}
					else{
						collectionView.removeElementSet(null)
					}
				}

				if (collectionView){
					collectionView.table.forceActiveFocus();
				}
			}
		}
	}
	
	Component {
		id: restoreAllDialogComp
		ImtControls.MessageDialog {
			width: Style.sizeHintM;
			title: qsTr("Restoring elements");
			onFinished: {
				let collectionView = collectionViewCommandsDelegate.collectionView
				if (!collectionView){
					return
				}

				if (buttonId == Enums.yes){
					if (collectionView.hasActiveFilter()){
						collectionView.restoreObjectSet(collectionView.collectionFilter)
					}
					else{
						collectionView.restoreObjectSet(null)
					}
				}

				if (collectionView){
					collectionView.table.forceActiveFocus();
				}
			}
		}
	}
}

