// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtauthgui 1.0

/**
 * ContractDocumentsPage
 *
 * The documents of a contract: the ones seen by all parties and the internal ones of the organization.
 * The shared files attached before the contract is concluded are part of its terms: the initiator attaches them,
 * and a new one asks the parties again. After the conclusion every party attaches files that are no terms.
 * A page of ContractView.
 */
Item {
	id: documentsPage

	anchors.fill: parent

	// ContractView
	property var editor: null

	readonly property bool __canAttach: documentsPage.editor ? documentsPage.editor.canEdit && documentsPage.editor.myParty !== null : false
	// An ended contract gets only internal documents
	readonly property bool __isEnded: documentsPage.editor !== null && documentsPage.editor.contract !== null
		&& (documentsPage.editor.contractState === "Terminated" || documentsPage.editor.contractState === "Expired"
			|| documentsPage.editor.contractState === "Superseded" || documentsPage.editor.contractState === "Cancelled")
	readonly property bool __isSigned: documentsPage.editor !== null && documentsPage.editor.contract !== null && !!documentsPage.editor.contract.signedAt
	readonly property bool __isInitiator: documentsPage.editor ? documentsPage.editor.isInitiator : false
	// The organization attaches a shared file now; the server checks the same
	readonly property bool __canShare: !documentsPage.__isEnded && (documentsPage.__isSigned || documentsPage.__isInitiator)
	readonly property bool __isInternalChosen: !documentsPage.__canShare || internalCheckBox.checkState === Qt.Checked

	readonly property var attachmentFilters: ["PDF (*.pdf)", "Word (*.docx)", "Word 97 (*.doc)", "Excel (*.xlsx)", "Image (*.png)", "Image (*.jpg)", "Image (*.jpeg)", "Text (*.txt)", "Archive (*.zip)"]
	readonly property var attachmentMimeTypes: ["application/pdf", "application/vnd.openxmlformats-officedocument.wordprocessingml.document", "application/msword",
		"application/vnd.openxmlformats-officedocument.spreadsheetml.sheet", "image/png", "image/jpeg", "image/jpeg", "text/plain", "application/zip"]

	readonly property var documentRows: documentsPage.__documentRows(documentsPage.editor ? documentsPage.editor.contract : null,
																	 documentsPage.editor ? documentsPage.editor.privateInfo : null)

	property bool __isInternal: false
	property string __replacesId: ""

	// A shared file is a part of the terms when it was attached before the contract was concluded
	function __isTerms(attachment) {
		if (attachment.isInternal)
			return false
		var signedAt = documentsPage.editor && documentsPage.editor.contract ? documentsPage.editor.contract.signedAt : ""
		return !signedAt || (!!attachment.addedAt && new Date(attachment.addedAt) <= new Date(signedAt))
	}

	// A new version of an own current file; the signed files of the terms stay
	function __canReplace(attachment) {
		if (!documentsPage.__canAttach || attachment.isReplaced)
			return false
		if (attachment.isInternal)
			return true
		return documentsPage.__canShare && attachment.addedByTenantId === documentsPage.editor.tenantId
			&& documentsPage.__isTerms(attachment) === !documentsPage.__isSigned
	}

	function __chooseFile(isInternal, replacesId) {
		documentsPage.__isInternal = isInternal
		documentsPage.__replacesId = replacesId
		var dialog = importDialogComp.createObject(documentsPage)
		dialog.open()
	}

	// Before the contract is concluded a shared file changes the terms: the parties are asked again, so the upload
	// says so first. An internal file, and a shared one after the conclusion, go at once.
	function attachChosenFile(fileName, mimeType, encodedData) {
		var isInternal = documentsPage.__isInternal
		var replacesId = documentsPage.__replacesId
		if (isInternal || documentsPage.__isSigned) {
			documentsPage.editor.attachDocument(fileName, mimeType, encodedData, isInternal, replacesId)
			return
		}
		var title = replacesId !== "" ? qsTr("Upload a new version") : qsTr("Attach a file of the terms")
		var message = qsTr("\"%1\" becomes a part of the terms. The parties get a new revision, and the signatures and approvals given so far are reset.").arg(fileName)
		ModalDialogManager.showConfirmationDialog(title, message, function(result) {
			if (result === Enums.yes)
				documentsPage.editor.attachDocument(fileName, mimeType, encodedData, isInternal, replacesId)
		})
	}

	function __documentRows(contract, privateInfo) {
		var rows = []
		var attachments = documentsPage.editor ? documentsPage.editor.attachments() : []
		for (var i = 0; i < attachments.length; i++) {
			var attachment = attachments[i]
			var stateText = attachment.isReplaced ? qsTr("Replaced") : qsTr("Current")
			if (documentsPage.__isTerms(attachment))
				stateText = stateText + " · " + qsTr("part of the terms")
			rows.push({"id": attachment.attachmentId,
					   "fileName": attachment.fileName || "",
					   "isInternal": attachment.isInternal === true,
					   "canReplace": documentsPage.__canReplace(attachment),
					   "added": ContractTexts.dateText(attachment.addedAt) + " · " + documentsPage.editor.partyName(attachment.addedByTenantId),
					   "visibility": attachment.isInternal ? qsTr("Internal") : qsTr("All parties"),
					   "state": stateText})
		}
		return rows
	}

	readonly property int __contentWidth: Math.min(documentsPage.width - 2 * Style.marginXL, Style.contentWidthMax)

	Column {
		id: headerItem

		anchors.top: parent.top
		anchors.topMargin: Style.marginXL
		anchors.left: parent.left
		anchors.leftMargin: Style.marginXL
		width: documentsPage.__contentWidth
		spacing: Style.marginM

		BaseText {
			id: descriptionText
			width: parent.width
			wrapMode: Text.WordWrap
			text: documentsPage.__isSigned
				? qsTr("The files of the terms were signed with the contract and stay. An internal document is seen by your organization only.")
				: documentsPage.__isInitiator
					? qsTr("The shared files are part of the terms: a new one asks the parties again. An internal document is seen by your organization only.")
					: qsTr("The initiator attaches the files of the terms. Your organization attaches internal documents, seen by it only.")
			font.pixelSize: Style.fontSizeS
			color: Style.inactiveTextColor
		}

		Row {
			id: attachControls
			spacing: Style.marginL
			visible: documentsPage.__canAttach

			Button {
				variant: "primary"
				text: qsTr("Attach file")
				enabled: documentsPage.editor ? !documentsPage.editor.isBusy : false
				onClicked: {
					documentsPage.__chooseFile(documentsPage.__isInternalChosen, "")
				}
			}

			CheckBox {
				id: internalCheckBox
				anchors.verticalCenter: parent.verticalCenter
				text: qsTr("Internal")
				tooltipText: documentsPage.__canShare ? qsTr("Seen by your organization only") : qsTr("Your organization attaches only internal documents now")
				enabled: documentsPage.__canShare
				checkState: documentsPage.__canShare ? Qt.Unchecked : Qt.Checked
			}
		}
	}

	BaseText {
		anchors.top: headerItem.bottom
		anchors.topMargin: Style.marginL
		anchors.left: headerItem.left
		visible: documentsPage.documentRows.length === 0
		text: qsTr("No files")
		color: Style.inactiveTextColor
	}

	Table {
		id: documentsTable

		anchors.top: headerItem.bottom
		anchors.topMargin: Style.marginL
		anchors.left: headerItem.left
		anchors.bottom: parent.bottom
		anchors.bottomMargin: Style.marginXL
		width: documentsPage.__contentWidth

		visible: documentsPage.documentRows.length > 0
		selectable: false
		elements: documentsPage.documentRows
	}

	TableHeaders {
		id: documentsHeaders

		Component.onCompleted: {
			addHeader("fileName", qsTr("File"), false, false)
			addHeader("visibility", qsTr("Seen by"), false, false)
			addHeader("added", qsTr("Added"), false, false)
			addHeader("state", qsTr("State"), false, false)
			addHeader("actions", "", false, false)
			documentsTable.setColumnContentById("fileName", documentFileComp)
			documentsTable.setColumnContentById("actions", documentActionsComp)
			documentsTable.headers = documentsHeaders

			// The file gets the widest column, the menu button its own width only
			documentsTable.setWidth()
			let fileIndex = documentsTable.getHeaderIndex("fileName")
			let actionsIndex = documentsTable.getHeaderIndex("actions")
			if (fileIndex >= 0 && actionsIndex >= 0 && documentsTable.widthDecorator.getItemsCount() > Math.max(fileIndex, actionsIndex)){
				documentsTable.widthDecorator.setData("WidthPercent", 35, fileIndex)
				documentsTable.widthDecorator.setData("Width", Style.controlHeightM + Style.marginM, actionsIndex)
				documentsTable.widthDecorator.setData("WidthPercent", -1, actionsIndex)
				documentsTable.setWidth()
			}
		}
	}

	property var menuRow: null

	function showDocumentActions(row, menuX, menuY) {
		documentsPage.menuRow = row
		documentActionsModel.clear()
		documentActionsModel.append({"id": "Download", "name": qsTr("Download"), "icon": "", "isEnabled": true})
		if (row.canReplace === true)
			documentActionsModel.append({"id": "NewVersion", "name": qsTr("New version..."), "icon": "", "isEnabled": documentsPage.editor ? !documentsPage.editor.isBusy : false})
		ModalDialogManager.openDialog(documentActionsPopupComp, {"x": menuX, "y": menuY, "model": documentActionsModel})
	}

	function runDocumentAction(commandId) {
		var row = documentsPage.menuRow
		if (!row)
			return
		if (commandId === "Download")
			documentsPage.editor.downloadDocument(row.id)
		else if (commandId === "NewVersion")
			documentsPage.__chooseFile(row.isInternal, row.id)
	}

	ListModel {
		id: documentActionsModel
	}

	Component {
		id: documentActionsPopupComp

		PopupMenuDialog {
			onFinished: {
				documentsPage.runDocumentAction(commandId)
			}
		}
	}

	// The name of the file downloads it
	Component {
		id: documentFileComp

		TableCellDelegateBase {
			id: documentFile

			readonly property var rowData: documentFile.getRowData()

			BaseText {
				anchors.verticalCenter: parent.verticalCenter
				anchors.left: parent.left
				anchors.leftMargin: Style.marginM
				width: Math.min(implicitWidth, parent.width - 2 * Style.marginM)
				text: documentFile.rowData ? documentFile.rowData.fileName : ""
				font.underline: fileLinkArea.containsMouse
				color: Style.linkColor
				elide: Text.ElideRight

				ClickArea {
					id: fileLinkArea
					anchors.fill: parent
					anchors.margins: -Style.spacingXS
					onClicked: {
						documentsPage.editor.downloadDocument(documentFile.rowData.id)
					}
				}
			}
		}
	}

	Component {
		id: documentActionsComp

		TableCellDelegateBase {
			id: documentActions

			readonly property var rowData: documentActions.getRowData()

			ToolButton {
				id: documentActionsButton
				anchors.centerIn: parent
				visible: documentActions.rowData !== null && documentActions.rowData !== undefined
				tooltipText: qsTr("Actions")
				iconSource: "qrc:/" + Style.getIconPath("Icons/More", Icon.State.On, Icon.Mode.Normal)
				decorator: Component {
					ToolButtonDecorator {
						color: "transparent"
						icon.width: Style.iconSizeXS
					}
				}

				onClicked: {
					// The menu ends at the button, so it stays inside the window at the right edge
					let point = documentActionsButton.mapToItem(null, documentActionsButton.width - Style.sizeHintXXS, documentActionsButton.height)
					documentsPage.showDocumentActions(documentActions.rowData, point.x, point.y)
				}
			}
		}
	}

	Component {
		id: importDialogComp

		FileImportDialog {
			id: importDialog
			nameFilters: documentsPage.attachmentFilters
			mimeTypes: documentsPage.attachmentMimeTypes

			onImportDialogResult: {
				documentsPage.attachChosenFile(fileNameWithExtension, mimeType, encodedData)
				importDialog.destroy()
			}

			onUnsupportedFileChosen: {
				PopupManager.addWarningMessage(qsTr("\"%1\" cannot be attached. Choose a PDF, Word, Excel, PNG, JPG, TXT or ZIP file.").arg(fileNameWithExtension), true)
				importDialog.destroy()
			}

			onRejected: {
				importDialog.destroy()
			}
		}
	}
}
