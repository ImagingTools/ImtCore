// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtguigql 1.0
import imtdocgui 1.0
import imtauthTenantsSdl 1.0
import imtauthTenantCollectionDocumentServiceSdl 1.0
import imtbaseCollectionDocumentServiceSdl 1.0

DocumentRepresentationController {
	id: root

	property string collectionId
	property string permissionPath

	// Created inside an organization a new one is its sub-organization: the server tells the parent and its permission scope
	requestRepresentationOnCreate: true

	// Every change reports its answer: the save waits for them. A change still on its way when a new organization is saved
	// would reach the server after the save, which refuses it outside of the organization, and the change would be lost
	waitForUpdatesBeforeSave: true

	representationModel: TenantData {
		m_isActive: true
	}

	// The organization is not read any more: a dialog that created it closes, and it is stored outside the context it
	// is read from, so the server would refuse the read
	property bool isReadBlocked: false

	function updateRepresentationFromDocument(){
		if (root.isReadBlocked)
			return

		startUpdateRepresentation(documentId, representationModel)

		documentIdInput.m_id = documentId
		documentIdInput.m_collectionId = root.collectionId

		getTenantRequest.send(documentIdInput)
	}

	function updateDocumentFromRepresentation(){
		startUpdateDocument(documentId)

		updateTenantInput.m_documentId = documentId
		updateTenantInput.m_tenant = representationModel

		return updateTenantRequest.send(updateTenantInput)
	}

	// The refused change was not applied: the reason is shown and the editor returns to what the document holds
	function rejectUpdate(message){
		root.updateDocumentFailed(root.documentId, message)
		root.updateRepresentationFromDocument()
	}

	// The fields of TenantData the editor reads
	readonly property var tenantFieldIds: ["id", "name", "description", "ownerId", "creatorId", "isActive", "createdAt", "updatedAt",
		"currentUserId", "currentUserOrganizationPermissions", "tenantPermissions", "parentTenantId", "parentTenantName",
		"isSystemTenant", "canEditTenantPermissions", "canSwitchOrganizationActive", "parentTenantPermissions", "ownerName", "creatorName", "icon"]

	property DocumentId documentIdInput: DocumentId {}
	property GqlSdlRequestSender getTenantRequest: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		gqlCommandId: ImtauthTenantCollectionDocumentServiceSdlCommandIds.s_getTenantRepresentation

		// The organization without its members and invitations: the members page reads them a portion at a time
		function getRequestedFields() {
			var fields = Gql.GqlObject("fields")
			for (var i = 0; i < root.tenantFieldIds.length; i++)
				fields.InsertField(root.tenantFieldIds[i])
			return fields
		}

		sdlObjectComp: Component {
			TenantData {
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

	property UpdateTenantFromRepresentationInput updateTenantInput: UpdateTenantFromRepresentationInput {}
	property GqlSdlRequestSender updateTenantRequest: GqlSdlRequestSender {
		permissionPath: root.permissionPath
		gqlCommandId: ImtauthTenantCollectionDocumentServiceSdlCommandIds.s_updateTenantFromRepresentation
		requestType: 1
		sdlObjectComp: Component {
			DocumentOperationStatus {
				onFinished: {
					if (m_status === "Success"){
						root.documentUpdated(root.documentId)
					}
					else{
						root.rejectUpdate(m_message !== "" ? m_message : qsTr("The organization could not be saved"))
					}
				}
			}
		}

		function onError(message, type){
			root.rejectUpdate(message)
		}
	}
}
