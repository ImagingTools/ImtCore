// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.15
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtauthgui 1.0

/**
 * The dialogs on the servers of products that registered themselves: authorization, permissions, rejection and removal.
 * The servers and the operations come from the API client (ServerInstanceApiClient).
 */
Item {
	id: dialogs

	property var apiClient: null

	function findInstance(instanceId){
		let instances = dialogs.apiClient ? dialogs.apiClient.instances : null
		if (!instances){
			return null
		}

		for (let i = 0; i < instances.count; i++){
			let instance = instances.get(i).item
			if (String(instance.m_id) === String(instanceId)){
				return instance
			}
		}

		return null
	}

	function getInstanceTitle(instance){
		let productName = instance.m_productName ? instance.m_productName : instance.m_productId
		return instance.m_instanceName ? productName + " (" + instance.m_instanceName + ")" : productName
	}

	// A waiting or rejected server is authorized, an authorized one gets other permissions
	function openAuthorizeDialog(instanceId){
		let instance = dialogs.findInstance(instanceId)
		if (!instance){
			PopupManager.addErrorMessage(qsTr("The server is not registered anymore"), true)
			return
		}

		ModalDialogManager.openDialog(authorizeDialogComp, {
										  "instanceId": String(instance.m_id),
										  "isAuthorized": instance.m_status === "Authorized",
										  "instanceTitle": dialogs.getInstanceTitle(instance),
										  "hostName": instance.m_hostName && instance.m_hostName !== instance.m_instanceName ? instance.m_hostName : "",
										  "verificationCode": instance.m_verificationCode ? instance.m_verificationCode : "",
										  "initialScopes": instance.m_scopes ? instance.m_scopes : []
									  })
	}

	function openRejectDialog(instanceId){
		ModalDialogManager.openDialog(confirmRejectDialogComp, {"instanceIds": [String(instanceId)]})
	}

	function openRemoveDialog(instanceIds){
		ModalDialogManager.openDialog(confirmRemoveDialogComp, {
										  "instanceIds": instanceIds,
										  "title": instanceIds.length > 1 ? qsTr("Remove %1 servers?").arg(instanceIds.length) : qsTr("Remove the server?")
									  })
	}

	Connections {
		target: dialogs.apiClient

		function onOperationFailed(message){
			PopupManager.addErrorMessage(message, true)
		}
	}

	Component {
		id: confirmRejectDialogComp

		MessageDialog {
			title: qsTr("Reject the server?")
			message: qsTr("Its token is revoked at once and the server stops working with this server.")

			property var instanceIds: []

			onFinished: {
				if (buttonId !== Enums.yes){
					return
				}

				for (let i = 0; i < instanceIds.length; i++){
					dialogs.apiClient.rejectInstance(instanceIds[i])
				}
			}
		}
	}

	Component {
		id: confirmRemoveDialogComp

		MessageDialog {
			message: qsTr("Its token is revoked at once. A running server registers again and waits for the authorization.")

			property var instanceIds: []

			onFinished: {
				if (buttonId !== Enums.yes){
					return
				}

				for (let i = 0; i < instanceIds.length; i++){
					dialogs.apiClient.removeInstance(instanceIds[i])
				}
			}
		}
	}

	Component {
		id: authorizeDialogComp

		Dialog {
			id: authorizeDialog
			title: authorizeDialog.isAuthorized ? qsTr("Permissions of the server") : qsTr("Authorize the server")
			width: Math.max(Style.sizeHintXXL, Math.min(ModalDialogManager.activeView.width - 100, 900))
			height: Math.max(Style.sizeHintL, Math.min(ModalDialogManager.activeView.height - 100, 900))
			backgroundColor: Style.baseColor

			// Set by openDialog after the dialog is created
			property string instanceId: ""
			property bool isAuthorized: false
			property string instanceTitle: ""
			property string hostName: ""
			property string verificationCode: ""
			property var initialScopes: []

			// Set by the content when it is created
			property var permissionsView: null

			onInitialScopesChanged: {
				authorizeDialog.updatePermissions()
			}

			onIsAuthorizedChanged: {
				authorizeDialog.setButtonName(Enums.apply, authorizeDialog.isAuthorized ? qsTr("Apply") : qsTr("Authorize"))
			}

			Connections {
				target: dialogs.apiClient

				function onProductServerChanged(){
					authorizeDialog.updatePermissions()
				}
			}

			function updatePermissions(){
				if (!authorizeDialog.permissionsView){
					return
				}

				let server = dialogs.apiClient ? dialogs.apiClient.productServer : null
				authorizeDialog.permissionsView.setPermissions(
							server ? server.groups : [],
							authorizeDialog.initialScopes ? authorizeDialog.initialScopes : [])

				authorizeDialog.updateApplyButton()
			}

			function updateApplyButton(){
				let hasPermissions = authorizeDialog.permissionsView !== null && authorizeDialog.permissionsView.hasPermissions
				authorizeDialog.setButtonEnabled(Enums.apply, hasPermissions)
			}

			onFinished: {
				if (buttonId !== Enums.apply || !authorizeDialog.permissionsView)
					return

				let scopes = authorizeDialog.permissionsView.getCheckedIds()
				if (authorizeDialog.isAuthorized){
					dialogs.apiClient.updateInstanceScopes(authorizeDialog.instanceId, scopes)
				}
				else{
					dialogs.apiClient.authorizeInstance(authorizeDialog.instanceId, scopes)
				}
			}

			Component.onCompleted: {
				clearButtons()
				addButton(Enums.apply, authorizeDialog.isAuthorized ? qsTr("Apply") : qsTr("Authorize"), false)
				addButton(Enums.cancel, qsTr("Cancel"), true)
			}

			contentComp: Component {
				Item {
					id: dialogContent
					width: authorizeDialog.width
					height: authorizeDialog.height - 3 * Style.controlHeightM - 2 * Style.marginXL

					Component.onCompleted: {
						authorizeDialog.permissionsView = permissionsView
						authorizeDialog.updatePermissions()
					}

					Column {
						id: headerColumn
						anchors.top: parent.top
						anchors.topMargin: Style.marginL
						anchors.horizontalCenter: parent.horizontalCenter
						width: parent.width - 2 * Style.marginXL
						spacing: Style.marginM

						BaseText {
							width: parent.width
							text: authorizeDialog.hostName !== "" ? qsTr("%1 on %2").arg(authorizeDialog.instanceTitle).arg(authorizeDialog.hostName) : authorizeDialog.instanceTitle
							font.bold: true
							wrapMode: Text.WordWrap
						}

						BaseText {
							width: parent.width
							visible: !authorizeDialog.isAuthorized
							text: qsTr("Verification code: %1. Authorize the server only if its log shows the same code.").arg(authorizeDialog.verificationCode)
							wrapMode: Text.WordWrap
						}

						BaseText {
							text: qsTr("Permissions")
							font.bold: true
						}
					}

					ServerTokenPermissionsView {
						id: permissionsView
						tableObjectName: "ServerInstancePermissionsView"
						anchors.top: headerColumn.bottom
						anchors.topMargin: Style.marginS
						anchors.bottom: parent.bottom
						anchors.left: headerColumn.left
						anchors.right: headerColumn.right
					}
				}
			}
		}
	}
}
