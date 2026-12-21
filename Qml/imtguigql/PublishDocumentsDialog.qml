// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0
import imtgui 1.0
import imtguigql 1.0
import imtbaseImtCollectionSdl 1.0

/**
 * PublishDocumentsDialog
 *
 * Publishes the selected documents of a collection to all users and organizations, or ends their publication.
 * The owner keeps all its rights; the publication tells what the others may do: only read or also edit the documents,
 * and whether they may delete them (for everyone).
 * When the dialog opens it reads the publication of the documents: the terms of a public document are shown, and the
 * publication can be ended.
 * The request itself is sent by the caller through the publicationRequested signal.
 */
Dialog {
	id: publishDialog

	width: Math.min(ModalDialogManager.activeView.width - 2 * Style.marginXL, Style.sizeHintXXL)
	backgroundColor: Style.baseColor
	title: publishDialog.objectIds.length === 1 && publishDialog.documentName !== ""
		? qsTr("Publish \"%1\"").arg(publishDialog.documentName)
		: qsTr("Publish %1 documents").arg(publishDialog.objectIds.length)

	property string collectionId: ""
	property var objectIds: []
	property string documentName: ""
	property var permissionPaths: ({})

	property bool isLoading: true
	property string errorText: ""
	// Number of the selected documents that are public now
	property int publicCount: 0
	// The terms of the publication
	property bool isEditable: false
	property bool isRemovable: false

	// isPublic false ends the publication; the terms are those of a publication only
	signal publicationRequested(bool isPublic, bool isReadOnly, bool isRemovable)

	Component.onCompleted: {
		addButton(Enums.ok, qsTr("Publish"), false)
		addButton(Enums.cancel, qsTr("Cancel"), true)
	}

	onStarted: {
		publishDialog.loadPublication()
	}

	onFinished: {
		if (buttonId == Enums.ok){
			publishDialog.publicationRequested(true, !publishDialog.isEditable, publishDialog.isRemovable)
		}
		else if (buttonId == Enums.no){
			publishDialog.publicationRequested(false, true, false)
		}
	}

	function loadPublication(){
		publishDialog.isLoading = true
		accessInput.m_collectionId = publishDialog.collectionId
		accessInput.m_objectIds = publishDialog.objectIds
		accessSender.send(accessInput)
	}

	// The terms of the first public document are shown; the documents that are not public get them too
	function readPublication(data){
		let publicCount = 0
		let items = data && data.items ? data.items : []
		for (let i = 0; i < items.length; i++){
			let item = items[i]
			if (!item.isPublic){
				continue
			}

			if (publicCount === 0){
				publishDialog.isEditable = item.isReadOnly === false
				publishDialog.isRemovable = item.isRemovable === true
			}

			publicCount++
		}

		publishDialog.publicCount = publicCount
		publishDialog.isLoading = false
		publishDialog.setButtonEnabled(Enums.ok, true)
		if (publicCount > 0){
			publishDialog.setButtonName(Enums.ok, publicCount === publishDialog.objectIds.length ? qsTr("Save") : qsTr("Publish"))
			publishDialog.addButton(Enums.no, qsTr("Stop publishing"), true)
		}
	}

	function getStateText(){
		if (publishDialog.errorText !== ""){
			return publishDialog.errorText
		}

		if (publishDialog.isLoading){
			return qsTr("Loading...")
		}

		if (publishDialog.publicCount === 0){
			return publishDialog.objectIds.length === 1 ? qsTr("The document is not published.") : qsTr("The documents are not published.")
		}

		if (publishDialog.publicCount === publishDialog.objectIds.length){
			return publishDialog.objectIds.length === 1 ? qsTr("The document is published.") : qsTr("The documents are published.")
		}

		return qsTr("Published: %1 of %2. Publishing gives all of them the terms below.").arg(publishDialog.publicCount).arg(publishDialog.objectIds.length)
	}

	contentComp: Component {
		Item {
			width: publishDialog.width
			height: bodyColumn.height + 2 * Style.marginXL

			Column {
				id: bodyColumn

				anchors.top: parent.top
				anchors.topMargin: Style.marginXL
				anchors.left: parent.left
				anchors.leftMargin: Style.marginXL
				anchors.right: parent.right
				anchors.rightMargin: Style.marginXL

				spacing: Style.marginL

				BaseText {
					width: parent.width
					text: qsTr("All users and organizations see the public documents. You stay their owner and keep all rights; the others get what you allow below.")
					color: Style.inactiveTextColor
					font.pixelSize: Style.fontSizeS
					wrapMode: Text.WordWrap
				}

				BaseText {
					width: parent.width
					text: publishDialog.getStateText()
					color: publishDialog.errorText !== "" ? Style.errorTextColor : Style.textColor
					wrapMode: Text.WordWrap
				}

				GroupElementView {
					width: parent.width
					visible: !publishDialog.isLoading && publishDialog.errorText === ""

					ElementView {
						name: qsTr("Access")
						description: publishDialog.isEditable
							? qsTr("Everybody can open and change the documents.")
							: qsTr("Everybody can open the documents, but cannot change them.")
						controlComp: Component {
							SegmentedButton {
								height: Style.controlHeightM
								isExclusive: true

								Button {
									checkable: true
									checked: !publishDialog.isEditable
									text: qsTr("Can view")
									widthFromDecorator: true
									heightFromDecorator: true
								}

								Button {
									checkable: true
									checked: publishDialog.isEditable
									text: qsTr("Can edit")
									widthFromDecorator: true
									heightFromDecorator: true
								}

								onClicked: {
									publishDialog.isEditable = index === 1
								}
							}
						}
					}

					SwitchElementView {
						id: removableSwitch

						name: qsTr("Others can delete")
						description: removableSwitch.checked
							? qsTr("Anybody can delete the documents, and they are deleted for everyone.")
							: qsTr("Only you can delete the documents.")
						checked: publishDialog.isRemovable

						onCheckedChanged: {
							publishDialog.isRemovable = removableSwitch.checked
						}
					}
				}
			}
		}
	}

	GetDocumentAccessInput {
		id: accessInput
	}

	GqlSdlRequestSender {
		id: accessSender

		gqlCommandId: ImtbaseImtCollectionSdlCommandIds.s_getDocumentAccess
		permissionPath: publishDialog.permissionPaths[gqlCommandId] || ""

		function onResult(data){
			if (!data || (data.errorMessage && data.errorMessage !== "")){
				publishDialog.isLoading = false
				publishDialog.errorText = data && data.errorMessage ? data.errorMessage : qsTr("The publication of the documents could not be read")
				return
			}

			publishDialog.readPublication(data)
		}

		function onError(message, type){
			publishDialog.isLoading = false
			publishDialog.errorText = message
		}
	}
}
