// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtdocgui 1.0
import imtguigql 1.0
import imtauthgui 1.0

/**
 * OrganizationEditorDialog
 *
 * The editor of the current organization, opened from the user panel instead of a page with all organizations.
 * An organization is edited from inside it, so `tenantId` is the current one; an empty one creates a new organization.
 *
 * The dialog keeps its own document of the organization: closing it asks about unsaved changes, and it blocks a switch
 * of the organization while they are there. A switch made anyway (e.g. by a notification of another organization)
 * closes it.
 */
Dialog {
	id: dialog

	objectName: "OrganizationEditorDialog"

	width: ModalDialogManager.activeView ? ModalDialogManager.activeView.width - 2 * Style.marginXL : Style.sizeHintXXXL
	height: ModalDialogManager.activeView ? ModalDialogManager.activeView.height - 2 * Style.marginXL : Style.sizeHintXXL
	title: dialog.tenantId === "" ? qsTr("New organization") : (dialog.tenantName !== "" ? dialog.tenantName : qsTr("Organization"))
	canMove: false
	backgroundColor: Style.baseColor
	// The close is asked about first: the editor may have unsaved changes
	notClosingButtons: Enums.cancel

	// The organization edited; empty for a new one
	property string tenantId: ""
	property string tenantName: ""
	// The relation of the user to it, as the server reports it (TenantRelationRules)
	property string relationScope: ""

	// Where the editor opens: the contracts, a contract, a proposal of a user or a role of the organization
	property bool openContractsPage: false
	property string contractToOpenId: ""
	property string proposalToOpenId: ""
	property string roleToOpenId: ""
	property string pageToOpenId: ""
	// Leaving and removing the organization are offered on its page General only; elsewhere the page takes the whole height
	property bool __generalPageShown: true

	// Transports; the dialog makes the GQL ones when none is given
	property var apiClient: null
	property var contractsApiClient: null
	property var connectionsApiClient: null
	property var proposalsApiClient: null
	property var documentService: null
	property string permissionPath: ""

	// A new organization is stored; the one who opened the dialog switches to it
	signal organizationCreated(string tenantId, string tenantName, bool isActive)
	// The user left or removed the organization
	signal organizationLeft(string tenantId)

	property Item __shell: null
	// The TenantEditor shown in the shell
	property Item __editor: null
	property bool __closing: false
	property bool __busy: false
	property bool __creationHandled: false
	// The dialog manager sets the parameters after the dialog is built and then starts it: the editor opens the
	// organization only then, or it would create a new one while tenantId is still empty
	property bool __started: false

	onStarted: dialog.__started = true

	TenantRelationRules {
		id: relationRules
	}

	Component.onCompleted: {
		if (!dialog.apiClient)
			dialog.apiClient = gqlApiClientComp.createObject(dialog)
		if (!dialog.contractsApiClient)
			dialog.contractsApiClient = gqlContractsApiClientComp.createObject(dialog)
		if (!dialog.connectionsApiClient)
			dialog.connectionsApiClient = gqlConnectionsApiClientComp.createObject(dialog)
		if (!dialog.proposalsApiClient)
			dialog.proposalsApiClient = gqlProposalsApiClientComp.createObject(dialog)
		if (!dialog.documentService)
			dialog.documentService = documentServiceComp.createObject(dialog)
		dialog.documentService.registerDocumentViewData("Tenant", "TenantEditor", tenantEditorComp, tenantDataControllerComp)
	}

	onFinished: {
		if (buttonId === Enums.cancel && !dialog.__closing)
			dialog.requestClose()
	}

	// Closes the dialog once the editors are closed; the user keeps it open by keeping the unsaved changes.
	// The editors of the sections (a member, a role, a group) hold documents of their own and are asked about first.
	function requestClose() {
		if (dialog.__editor && !dialog.__editor.isNewTenant) {
			dialog.__editor.requestLeave(function(left) {
				if (left)
					dialog.__closeShell()
			})
			return
		}
		dialog.__closeShell()
	}

	function __closeShell() {
		if (!dialog.__shell) {
			dialog.closeNow()
			return
		}
		dialog.__shell.shellView.requestClose(function(closed) {
			if (closed)
				dialog.closeNow()
		})
	}

	// The editor saved its organization. A dialog opened to create one is done with the first save: a stored
	// organization is edited only from inside it. The editor may have read the stored organization again before
	// the save is reported, so the dialog, not the editor, knows that it created the organization.
	function documentSaved(savedTenantId, tenantName, isActive) {
		// Deactivated by the user, see TenantGeneralPage: nobody works in it any more. The organizations are read with the new session
		if (!isActive && dialog.tenantId !== "" && dialog.tenantId === AuthorizationController.currentTenantId) {
			AuthorizationController.leaveClosedOrganization(dialog.tenantId, "")
			return
		}

		// A new or renamed organization shows in the organization switcher
		AuthorizationController.notifyOrganizationsChanged()

		// The save of a new organization is reported more than once
		if (dialog.tenantId !== "" || dialog.__creationHandled || !savedTenantId)
			return
		dialog.__creationHandled = true

		dialog.organizationCreated(savedTenantId, tenantName, isActive)
		dialog.closeNow()
	}

	// Closes without asking: the document goes with the shell
	function closeNow() {
		if (dialog.__closing)
			return
		dialog.__closing = true
		// The dialogs opened from the editor work with its transports
		ModalDialogManager.closeAbove(dialog.uuid)
		dialog.notClosingButtons = 0
		dialog.finished(Enums.cancel)
	}

	function canLeave() {
		return dialog.tenantId !== "" && relationRules.canLeave(dialog.relationScope)
	}

	function canRemove() {
		return dialog.tenantId !== "" && relationRules.canRemove(dialog.relationScope)
	}

	function leave() {
		if (!dialog.canLeave() || dialog.__busy)
			return
		dialog.__busy = true
		AuthorizationController.setOrganizationClosedByUser(dialog.tenantId)
		dialog.apiClient.leaveOrganization(dialog.tenantId, function(errorText) {
			dialog.__finishLeaving(errorText, qsTr("You left the organization \"%1\".").arg(dialog.tenantName))
		})
	}

	function remove() {
		if (!dialog.canRemove() || dialog.__busy)
			return
		dialog.__busy = true
		AuthorizationController.setOrganizationClosedByUser(dialog.tenantId)
		dialog.apiClient.removeOrganization(dialog.tenantId, function(errorText) {
			dialog.__finishLeaving(errorText, qsTr("The organization \"%1\" was removed.").arg(dialog.tenantName))
		})
	}

	function __finishLeaving(errorText, doneText) {
		dialog.__busy = false
		if (errorText !== "") {
			AuthorizationController.setOrganizationClosedByUser("")
			PopupManager.addErrorMessage(errorText, true)
			return
		}
		PopupManager.addInfoMessage(doneText, true)
		dialog.organizationLeft(dialog.tenantId)
		dialog.closeNow()
	}

	// While the organization has unsaved changes it is not switched implicitly; a switch made anyway closes the dialog
	Connections {
		target: AuthorizationController

		function onCheckImplicitTenantSwitch(request) {
			if (dialog.documentService && MainDocumentService.hasUnsavedDocuments(dialog.documentService))
				request.blocked = true
			if (dialog.__editor && dialog.__editor.hasUnsavedEditors())
				request.blocked = true
		}

		function onTenantRenamed(tenantId, tenantName) {
			if (tenantId === dialog.tenantId)
				dialog.tenantName = tenantName
		}

		function onTenantSelected(tenantId) {
			// Leaving or removing the organization: the dialog ends with the answer, and says how it went
			if (dialog.__busy)
				return
			if (dialog.tenantId !== "" && tenantId !== dialog.tenantId)
				dialog.closeNow()
		}
	}

	Component {
		id: leaveConfirmDialogComp

		MessageDialog {
			width: Style.sizeHintM
			title: qsTr("Leave organization")
			message: qsTr("Are you sure you want to leave \"%1\"? You lose access to its documents at once and come back only with a new invitation.").arg(dialog.tenantName)
			onFinished: {
				if (buttonId == Enums.yes)
					dialog.leave()
			}
		}
	}

	Component {
		id: removeConfirmDialogComp

		MessageDialog {
			width: Style.sizeHintM
			title: qsTr("Remove organization")
			message: qsTr("Remove the organization \"%1\" with its members, roles, groups and contracts?").arg(dialog.tenantName)
				+ "\n\n" + qsTr("Nobody can open its documents any more. This cannot be undone.")
			onFinished: {
				if (buttonId == Enums.yes)
					dialog.remove()
			}
		}
	}

	contentComp: Component {
		Item {
			id: content

			width: dialog.width
			height: dialog.height - Style.controlHeightL

			Loader {
				id: shellLoader

				anchors.top: parent.top
				anchors.left: parent.left
				anchors.right: parent.right
				anchors.bottom: footer.visible ? footer.top : parent.bottom
				// The rounded corners of the dialog stay free
				anchors.bottomMargin: Style.radiusM

				active: dialog.__started

				sourceComponent: Component {
					SimpleDocumentEditorShell {
						id: shell

						anchors.fill: parent

						documentManager: dialog.documentService
						objectTypeId: "Tenant"
						objectId: dialog.tenantId
						createNew: dialog.tenantId === ""
						generateNewId: dialog.tenantId === ""

						onClosed: dialog.closeNow()

						Component.onCompleted: dialog.__shell = shell
						Component.onDestruction: {
							if (dialog && dialog.__shell === shell)
								dialog.__shell = null
						}
					}
				}
			}

			Row {
				id: footer

				anchors.right: parent.right
				anchors.rightMargin: Style.marginL
				anchors.bottom: parent.bottom
				anchors.bottomMargin: Style.marginM

				height: visible ? Style.controlHeightM : 0
				spacing: Style.spacingM
				visible: dialog.__generalPageShown && (dialog.canLeave() || dialog.canRemove())

				Button {
					id: leaveButton
					objectName: "LeaveOrganizationButton"

					text: qsTr("Leave organization")
					visible: dialog.canLeave()
					enabled: !dialog.__busy

					onClicked: {
						ModalDialogManager.openDialog(leaveConfirmDialogComp, {})
					}
				}

				Button {
					id: removeButton
					objectName: "RemoveOrganizationButton"

					text: qsTr("Remove organization")
					visible: dialog.canRemove()
					enabled: !dialog.__busy

					onClicked: {
						ModalDialogManager.openDialog(removeConfirmDialogComp, {})
					}
				}
			}
		}
	}

	Component {
		id: gqlApiClientComp

		GqlBasedTenantManagementApiClient {
			roleNavigationPath: "Tenants/Role/"
		}
	}

	Component {
		id: gqlContractsApiClientComp

		GqlBasedContractsApiClient {}
	}

	Component {
		id: gqlConnectionsApiClientComp

		GqlBasedUserConnectionsApiClient {}
	}

	Component {
		id: gqlProposalsApiClientComp

		GqlBasedContractProposalsApiClient {}
	}

	Component {
		id: documentServiceComp

		GqlBasedCollectionDocumentService {
			collectionId: "Tenants"
		}
	}

	Component {
		id: tenantEditorComp

		TenantEditor {
			id: tenantEditor

			apiClient: dialog.apiClient
			contractsApiClient: dialog.contractsApiClient
			connectionsApiClient: dialog.connectionsApiClient
			proposalsApiClient: dialog.proposalsApiClient
			propertiesControllerComp: tenantPropertiesControllerComp
			openContractsPage: dialog.openContractsPage
			contractToOpenId: dialog.contractToOpenId
			proposalToOpenId: dialog.proposalToOpenId
			roleToOpenId: dialog.roleToOpenId
			pageToOpenId: dialog.pageToOpenId
			commandsControllerComp: Component {
				GqlBasedCommandsController {
					typeId: "Tenant"
				}
			}
			commandsPanelVisible: tenantEditor.isNewTenant

			Component.onCompleted: dialog.__editor = tenantEditor
			Component.onDestruction: {
				if (dialog && dialog.__editor === tenantEditor)
					dialog.__editor = null
			}

			onContractsPageOpenHandled: dialog.openContractsPage = false
			onContractOpenHandled: dialog.contractToOpenId = ""
			onProposalOpenHandled: dialog.proposalToOpenId = ""
			onRoleOpenHandled: dialog.roleToOpenId = ""
			onPageOpenHandled: dialog.pageToOpenId = ""
			onIsGeneralPageShownChanged: dialog.__generalPageShown = tenantEditor.isGeneralPageShown

			onDocumentSaved: {
				var tenantId = dialog.documentService.getDocumentObjectId(tenantEditor.documentId)
				var isActive = !tenantEditor.tenantData || tenantEditor.tenantData.m_isActive !== false
				var tenantName = tenantEditor.tenantData ? tenantEditor.tenantData.m_name : ""
				dialog.documentSaved(tenantId, tenantName, isActive)
			}
		}
	}

	Component {
		id: tenantDataControllerComp

		TenantRepresentationController {
			collectionId: "Tenants"
			permissionPath: dialog.permissionPath
			// The created organization is read only from inside it: the reread after its save races the switch to it
			isReadBlocked: dialog.__creationHandled
		}
	}

	Component {
		id: tenantPropertiesControllerComp

		TenantPropertiesRepresentationController {
			collectionId: "Tenants"
			permissionPath: dialog.permissionPath
		}
	}
}
