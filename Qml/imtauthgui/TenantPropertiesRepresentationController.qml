// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import imtguigql 1.0
import imtdocgui 1.0
import imtauthTenantCollectionDocumentServiceSdl 1.0
import imtbaseCollectionDocumentServiceSdl 1.0

// The name, the description and the state of a stored organization, changed by one command
CommandRepresentationController {
	id: root

	property string collectionId
	property string permissionPath

	representationModel: TenantProperties {}

	function updateRepresentationFromDocument(){
		startUpdateRepresentation(documentId, representationModel)

		documentIdInput.m_id = documentId
		documentIdInput.m_collectionId = root.collectionId

		getPropertiesRequest.send(documentIdInput)
	}

	// Each command has its own sender, so a late answer of a lost command is told from the answer of the next one
	function sendCommand(){
		let sender = setPropertiesSenderComp.createObject(root)
		sender.input.m_documentId = documentId
		sender.input.m_properties = representationModel

		let requestId = sender.send(sender.input)
		if (requestId === ""){
			sender.destroy()
		}

		return requestId
	}

	property DocumentId documentIdInput: DocumentId {}
	property GqlSdlRequestSender getPropertiesRequest: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		gqlCommandId: ImtauthTenantCollectionDocumentServiceSdlCommandIds.s_getTenantProperties
		sdlObjectComp: Component {
			TenantProperties {
				onFinished: {
					root.representationModel.copyFrom(this)
					root.representationUpdated(root.documentId, root.representationModel)
				}
			}
		}

		function onError(message, type){
			root.updateRepresentationFailed(root.documentId, message)
		}
	}

	property Component setPropertiesSenderComp: Component {
		GqlSdlRequestSender {
			id: setPropertiesSender

			property SetTenantPropertiesInput input: SetTenantPropertiesInput {}

			permissionPath: root.permissionPath
			gqlCommandId: ImtauthTenantCollectionDocumentServiceSdlCommandIds.s_setTenantProperties
			requestType: 1
			sdlObjectComp: Component {
				DocumentOperationStatus {
					onFinished: {
						if (m_status === "Success"){
							root.commandFinished(setPropertiesSender.requestId)
						}
						else{
							root.commandFailed(setPropertiesSender.requestId, m_message !== "" ? m_message : qsTr("The organization could not be saved"))
						}
					}
				}
			}

			// Emitted once per request; an answer already handled above is not handled again
			onFinished: {
				if (status !== 1){
					root.commandFailed(setPropertiesSender.requestId, qsTr("The organization could not be saved"))
				}
				setPropertiesSender.destroy()
			}

			function onError(message, type){
				root.commandFailed(setPropertiesSender.requestId, message)
				setPropertiesSender.destroy()
			}
		}
	}
}
