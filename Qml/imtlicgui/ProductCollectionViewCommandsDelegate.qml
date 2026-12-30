import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import Qt.labs.platform 1.1
import imtcolgui 1.0
import imtdocgui 1.0
import imtcontrols 1.0
import imtlicProductsSdl 1.0
import imtguigql 1.0
import imtauthgui 1.0
import imtbaseImtCollectionSdl 1.0

DocCollectionViewDelegate {
	id: container;
	revisionsPermissionPath: "/ProductManagement/Revisions";

	property bool importingHardwareModel: false
	property bool importPreviewEnabled: false
	property var importScope: null
	property var importDraft: null
	
	removeDialogTitle: qsTr("Deleting a product");
	removeNameFieldId: "productName";
	
	exportFileDialog.nameFilters: ["Xml files (*.xml)", "C++ Header Files (*.h)"];
	importFileDialog.nameFilters: ["Xml files (*.xml)", "C++ Header Files (*.h)"];
	importDialogMimeTypes: ["application/xml", "text/x-c"]
	exportDialogMimeTypes: ["application/xml", "text/x-c"]
	exportFileDialog.title: qsTr("Export the product to a file");
	importFileDialog.title: importingHardwareModel ? qsTr("Choose a hardware model file to import") : qsTr("Choose a product file to import");

	importObjectTypeId: "Product";
	canSetDescription: true
	canRename: true

	// Let the shared delegate update Move, Share and the other selection-dependent commands.
	// Product editors and exports accept only one document at a time.
	function updateStateCustomCommands(selection, commandsController, elementsModel){
		if (selection.length !== 1){
			commandsController.setCommandIsEnabled("Remove", false);
			commandsController.setCommandIsEnabled("Edit", false);
			commandsController.setCommandIsEnabled("Export", false);
		}
	}

	onSelectionChanged: {
		if (selectedIndexes.length > 0){
			let index = selectedIndexes[0]
			let productId = container.collectionView.table.elements.getData("productId", index);
			let fileName = productId + "Features"
			
			exportFileDialog.currentFile = fileName + ".xml";
		}
	}
	
	Component {
		id: messageErrorDialog;
		
		ErrorDialog {}
	}
	
	// Shown before the file dialog: importing always writes the features the file carries
	// into the shared feature collection (CProductCollectionControllerComp::OnImportObject).
	// One string literal, not a concatenation: lupdate cannot extract qsTr() when
	// its argument is built with "+".
	Component {
		id: importWarningComp;

		MessageDialog {
			title: container.importingHardwareModel ? qsTr("Import a hardware model") : qsTr("Import a product");
			message: container.importingHardwareModel
				? qsTr("Choose an XML file or a C++ header exported by Lisa. A hardware model with an existing ID is not imported.\n\nIf the file contains features, importing may add or replace those entries in the shared feature catalog. This can affect other products and licenses that use those features.\n\nChoose a file and import?")
				: qsTr("Importing overwrites features.\n\nThe product from the file (XML or the C++ header Lisa exports) is added to the collection; a product whose id already exists is not imported. Every feature it carries is written into the shared feature collection: features that are not there yet are created, and features that already exist are replaced by the version from the file. Other products and licenses that use those features get the replacement as well.\n\nChoose a file and import?");

			onFinished: {
				if (buttonId !== Enums.yes){
					return;
				}

				container.importFileDialog.open();
			}
		}
	}

	function onImport(){
		if (!importPreviewEnabled){
			ModalDialogManager.openDialog(importWarningComp, {});
			return;
		}
		if (importDraft || !collectionView || !collectionView.dataController){
			return;
		}

		importScope = {
			"userId": AuthorizationController.getUserId(),
			"tenantId": AuthorizationController.currentTenantId,
			"productId": AuthorizationController.productId,
			"collectionId": collectionView.collectionId
		};
		importFileDialog.open();
	}

	function onImportDialogResult(name, fileData, mimeType){
		if (!importPreviewEnabled){
			if (collectionView && collectionView.dataController){
				collectionView.dataController.importObject(importObjectTypeId, name, "", fileData, mimeType);
			}
			return;
		}
		if (importDraft || !importScope){
			return;
		}
		const scope = importScope;
		importScope = null;
		if (!matchesImportScope(scope)){
			PopupManager.addErrorMessage(qsTr("The active catalog has changed. Choose the file again."), true);
			return;
		}

		importDraft = {"scope": scope, "name": name, "fileData": fileData, "mimeType": mimeType, "previewToken": ""};
		sendImportDraft(true);
	}

	function matchesImportScope(scope){
		return collectionView && collectionView.dataController &&
			collectionView.collectionId === scope.collectionId &&
			AuthorizationController.getUserId() === scope.userId &&
			AuthorizationController.currentTenantId === scope.tenantId &&
			AuthorizationController.productId === scope.productId;
	}

	function discardImportDraft(){
		importDraft = null;
		previewImportInput.m_fileData = "";
		previewImportInput.m_expectedPreview = "";
	}

	function sendImportDraft(preview){
		const draft = importDraft;
		if (!draft || !matchesImportScope(draft.scope)){
			discardImportDraft();
			PopupManager.addErrorMessage(qsTr("The active catalog has changed. Choose the file again."), true);
			return;
		}

		if (!preview){
			if (!draft.previewToken || draft.applying){
				return;
			}
			draft.applying = true;
		}

		previewImportInput.m_collectionId = draft.scope.collectionId;
		previewImportInput.m_typeId = importObjectTypeId;
		previewImportInput.m_name = draft.name;
		previewImportInput.m_fileData = draft.fileData;
		previewImportInput.m_mimeType = draft.mimeType;
		previewImportInput.m_preview = preview;
		previewImportInput.m_expectedPreview = preview ? "" : draft.previewToken;
		previewImportRequest.send(previewImportInput);
	}

	function handleImportResponse(success, previewToken, features, objectId){
		const draft = importDraft;
		if (!draft){
			return;
		}
		if (!matchesImportScope(draft.scope)){
			discardImportDraft();
			return;
		}
		if (!success){
			discardImportDraft();
			PopupManager.addErrorMessage(qsTr("The catalog import could not be completed."), true);
			return;
		}
		if (draft.previewToken !== ""){
			discardImportDraft();
			collectionView.dataController.imported(objectId);
			return;
		}
		if (!previewToken){
			discardImportDraft();
			PopupManager.addErrorMessage(qsTr("The server did not return an import preview."), true);
			return;
		}

		draft.previewToken = previewToken;
		const added = [];
		const replaced = [];
		for (let i = 0; features && i < features.getItemsCount(); ++i){
			const name = features.getData("m_name", i);
			const replaces = features.getData("m_replacesExisting", i);
			if (replaces === true || replaces === 1 || replaces === "true"){
				replaced.push(name);
			}
			else{
				added.push(name);
			}
		}

		let message = qsTr("File: %1").arg(draft.name) + "\n\n";
		if (!added.length && !replaced.length){
			message += qsTr("No shared Features will be added or replaced.");
		}
		if (added.length){
			message += qsTr("Features to add (%1):").arg(added.length) + "\n• " + added.join("\n• ");
		}
		if (replaced.length){
			message += (added.length ? "\n\n" : "") + qsTr("Features to replace (%1):").arg(replaced.length) + "\n• " + replaced.join("\n• ");
			message += "\n\n" + qsTr("Replacing a Feature can affect other products and licenses that use it.");
		}
		ModalDialogManager.openDialog(importPreviewComp, {"message": message, "hasReplacements": replaced.length > 0});
	}

	ImportObjectInput {
		id: previewImportInput
	}

	GqlSdlRequestSender {
		id: previewImportRequest
		gqlCommandId: ImtbaseImtCollectionSdlCommandIds.s_importObject
		requestType: 1
		releasePreviousResponse: true
		permissionPath: container.collectionView ? container.collectionView.permissionPaths[gqlCommandId] || "" : ""

		function getHeaders(){
			return container.collectionView && container.collectionView.dataController
				? container.collectionView.dataController.getHeaders() : {};
		}

		function onError(message, type){
			container.discardImportDraft();
			PopupManager.addErrorMessage(message || qsTr("The catalog import could not be completed."), true);
			finished(-1);
		}

		onFinished: {
			if (status < 0 && container.importDraft){
				container.discardImportDraft();
				PopupManager.addErrorMessage(qsTr("The catalog import could not be completed."), true);
			}
		}

		sdlObjectComp: Component {
			ImportObjectPayload {
				onFinished: container.handleImportResponse(m_success, m_previewToken, m_previewChanges, m_objectId)
			}
		}
	}

	Component {
		id: importPreviewComp;

		Dialog {
			id: importPreviewDialog
			width: Style.sizeHintL
			title: container.importingHardwareModel ? qsTr("Review hardware model import") : qsTr("Review product import")
			forceFocus: true

			property string message
			property bool hasReplacements: false

			Component.onCompleted: {
				addButton(Enums.ok, qsTr("Import"), true, false, hasReplacements ? "danger" : "primary");
				addButton(Enums.cancel, qsTr("Cancel"), true, true);
			}

			onFinished: {
				if (buttonId === Enums.ok){
					container.sendImportDraft(false);
				}
				else{
					container.discardImportDraft();
				}
			}

			contentComp: Component {
				Flickable {
					width: importPreviewDialog.width
					height: Math.min(previewText.contentHeight + 2 * Style.marginL, Style.sizeHintM)
					contentWidth: width
					contentHeight: previewText.contentHeight + 2 * Style.marginL
					clip: true

					TextEdit {
						id: previewText
						x: Style.marginL
						y: Style.marginL
						width: parent.width - 2 * Style.marginL
						text: importPreviewDialog.message
						textFormat: TextEdit.PlainText
						readOnly: true
						wrapMode: TextEdit.Wrap
						color: Style.textColor
						font.pixelSize: Style.fontSizeM
					}
				}
			}
		}
	}
	
	function onRename(){
		let indexes = container.collectionView.table.getSelectedIndexes();
		if (indexes.length > 0){
			let selectedName = container.collectionView.table.elements.getData("productName", indexes[0]);
			ModalDialogManager.openDialog(renameDialogComp, {"message": qsTr("Please enter the name of the document:"), "inputValue": selectedName});
		}
	}
}
