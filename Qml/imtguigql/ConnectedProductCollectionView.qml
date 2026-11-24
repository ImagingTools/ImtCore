// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0
import imtdocgui 1.0
import imtauthConnectedProductsSdl 1.0
import imtauthServerTokensSdl 1.0
import imtguigql 1.0

RemoteCollectionView {
	id: productCollectionView

	collectionId: "ConnectedProducts"
	visibleMetaInfo: false
	documentCollectionFilter: null
	showRemoteChangesAlert: false

	additionalFieldIds: [ConnectedProductItemDataTypeMetaInfo.s_productId, ConnectedProductItemDataTypeMetaInfo.s_enrollmentStatus]

	property var documentManager: null

	// The enrollment of the selected server: "" for a product added here
	function getSelectedEnrollmentStatus(){
		let indexes = productCollectionView.table.getSelectedIndexes()
		if (indexes.length !== 1 || !productCollectionView.table.elements.containsKey("enrollmentStatus", indexes[0])){
			return ""
		}

		return String(productCollectionView.table.elements.getData("enrollmentStatus", indexes[0]))
	}

	function updateEnrollmentCommands(){
		let commandsController = productCollectionView.commandsController
		if (!commandsController){
			return
		}

		let status = productCollectionView.getSelectedEnrollmentStatus()
		commandsController.setCommandIsEnabled("Approve", status === "Pending" || status === "Rejected")
		commandsController.setCommandIsEnabled("Reject", status === "Pending" || status === "Approved")
	}

	function setEnrollmentStatus(approved){
		let indexes = productCollectionView.table.getSelectedIndexes()
		if (indexes.length !== 1){
			return
		}

		enrollmentStatusInput.m_clientProductId = productCollectionView.table.elements.getData("productId", indexes[0])
		enrollmentStatusInput.m_approved = approved
		enrollmentStatusRequest.send(enrollmentStatusInput)
	}

	onElementsChanged: productCollectionView.updateEnrollmentCommands()
	onSelectionChanged: productCollectionView.updateEnrollmentCommands()

	Connections {
		target: productCollectionView.commandsController ? productCollectionView.commandsController : null

		function onCommandsChanged(){
			productCollectionView.updateEnrollmentCommands()
		}
	}

	onCommandActivated: {
		if (commandId === "Approve"){
			productCollectionView.setEnrollmentStatus(true)
		}
		else if (commandId === "Reject"){
			ModalDialogManager.showConfirmationDialog(
						qsTr("Reject the server"),
						qsTr("The server is disconnected and its tokens are revoked. Reject it?"),
						function(result){
							if (result === Enums.yes){
								productCollectionView.setEnrollmentStatus(false)
							}
						})
		}
	}

	SetServerEnrollmentStatusInput {
		id: enrollmentStatusInput
	}

	GqlSdlRequestSender {
		id: enrollmentStatusRequest
		gqlCommandId: ImtauthServerTokensSdlCommandIds.s_setServerEnrollmentStatus
		requestType: 1

		sdlObjectComp: Component {
			SetServerEnrollmentStatusPayload {
				onFinished: {
					productCollectionView.doUpdateGui()
				}
			}
		}

		function onError(message, type){
			PopupManager.addErrorMessage(message, true)
		}
	}

	commandsDelegateComp: Component {
		DocCollectionViewDelegate {
			collectionView: productCollectionView
			documentManager: productCollectionView.documentManager

			removeDialogTitle: qsTr("Removing a product")
			removeNameFieldId: "productId"
			removeConsequenceText: qsTr("All tokens of its servers are revoked. Its roles stay.")

			Component.onCompleted: {
				registerDocumentType("ConnectedProduct", qsTr("Product"))
			}

			function updateStateBaseCommands(selection, commandsController, elementsModel){
				if (commandsController){
					commandsController.setCommandIsEnabled("Remove", selection.length > 0)
					commandsController.setCommandIsEnabled("Edit", selection.length === 1)
				}
			}
		}
	}

	Component.onCompleted: {
		table.setSortingInfo(ConnectedProductItemDataTypeMetaInfo.s_productId, "ASC")
	}

	// The state of a server changes without a change of the collection
	onVisibleChanged: {
		if (productCollectionView.visible){
			productCollectionView.doUpdateGui()
		}
	}
}
