// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtcolgui 1.0
import imtauthgui 1.0
import imtauthUsersSdl 1.0

/**
 * TenantGeneralPage
 *
 * General tab of the TenantEditor — the name, the description and the state of the organization.
 *
 * A new organization: the model is the organization itself, a change goes to it at once and is saved with it.
 * A stored organization: the page is a view of the document with its own representation (TenantProperties):
 * the fields are edited as a form and saved by one command, the fields are locked until the server answers,
 * a refused command shows the organization again (see CommandRepresentationController).
 *
 * Uses the same layout as the document editors: a section title over a card of label | field rows.
 */
ViewBase {
	id: generalPage

	anchors.fill: parent
	commandsPanelVisible: false
	contentColor: Style.baseColor

	// The organization: its owner and parent are shown from it
	property var tenantData: null
	property var stateManager: null

	// The dangerous actions under the profile: the dialog of the organization decides who may leave or remove it
	property bool canLeave: false
	property bool canRemove: false
	property bool dangerActionsBusy: false
	readonly property bool hasDangerActions: generalPage.canLeave || generalPage.canRemove

	signal leaveRequested()
	signal removeRequested()

	readonly property bool __canEditName: generalPage.stateManager
		? (generalPage.stateManager.isNewTenant || generalPage.stateManager.canChangeOrganizationName)
		: false
	readonly property bool __canEditDescription: generalPage.stateManager
		? (generalPage.stateManager.isNewTenant || generalPage.stateManager.canChangeOrganizationDescription)
		: false
	readonly property bool __canEditIsActive: generalPage.stateManager
		? (generalPage.stateManager.isNewTenant || generalPage.stateManager.canSwitchOrganizationActive)
		: false
	readonly property bool __isNewTenant: generalPage.stateManager ? generalPage.stateManager.isNewTenant : false
	// The users to pick the owner from are listed only to whoever may view users
	readonly property bool __canPickOwner: PermissionsController.checkPermission("/Administration/Users/View")

	// The command saving the form has no answer yet
	property bool __commandInProgress: false
	// The values last shown from the model: the form has changes while the fields differ from them
	property string __shownName: ""
	property string __shownDescription: ""
	property bool __shownIsActive: false
	readonly property bool hasUnsavedChanges: !generalPage.__isNewTenant
		&& (nameInput.text !== generalPage.__shownName
			|| descriptionInput.text !== generalPage.__shownDescription
			|| isActiveSwitch.checked !== generalPage.__shownIsActive)
	// The required name is empty in the form, once the form shows the organization
	readonly property bool nameMissing: generalPage.__shown && generalPage.__canEditName && nameInput.text.trim() === ""
	property bool __shown: false
	// The user deactivates the organization: the server ends their work in it with the save, perhaps before it answers
	property bool __deactivating: false

	// Called by the representation controller of a stored organization
	function setCommandInProgress(value) {
		generalPage.__commandInProgress = value
		// The model holds what was sent: the form has no changes now; a refused command shows the organization again
		if (!value)
			generalPage.__takeShownFromModel()
	}

	function __takeShownFromModel() {
		generalPage.__shownName = generalPage.model.m_name || ""
		generalPage.__shownDescription = generalPage.model.m_description || ""
		generalPage.__shownIsActive = generalPage.model.m_isActive === true
	}

	function updateGui() {
		// The deactivation was refused: the organization is shown again as it is
		if (generalPage.__deactivating && generalPage.model.m_isActive) {
			generalPage.__deactivating = false
			AuthorizationController.setOrganizationClosedByUser("")
		}

		// A change of the organization from elsewhere does not overwrite the changes of the form
		if (generalPage.__isNewTenant) {
			// The form of a new organization is written to the model while the user types on: a field the user
			// changed since the model was last shown keeps the text, the answer to an earlier field arrives later
			if (nameInput.text === generalPage.__shownName)
				nameInput.text = generalPage.model.m_name || ""
			if (descriptionInput.text === generalPage.__shownDescription)
				descriptionInput.text = generalPage.model.m_description || ""
			if (isActiveSwitch.checked === generalPage.__shownIsActive)
				isActiveSwitch.checked = generalPage.model.m_isActive === true
			generalPage.__takeShownFromModel()
		}
		else if (!generalPage.hasUnsavedChanges) {
			nameInput.text = generalPage.model.m_name || ""
			descriptionInput.text = generalPage.model.m_description || ""
			isActiveSwitch.checked = generalPage.model.m_isActive === true
			generalPage.__takeShownFromModel()
		}

		if (generalPage.__isNewTenant && generalPage.tenantData) {
			ownerSelect.selectedId = generalPage.tenantData.m_ownerId
			ownerSelect.selectedText = generalPage.tenantData.m_ownerName
		}
		generalPage.__shown = true
	}

	function updateModel() {
		generalPage.model.m_name = nameInput.text
		generalPage.model.m_description = descriptionInput.text
		generalPage.model.m_isActive = isActiveSwitch.checked
	}

	// The field the user edited last: the focus comes back to it when the row of the save goes
	property Item __lastEditedField: null
	readonly property bool __isFieldFocused: nameInput.controlItem.activeFocus || descriptionInput.controlItem.activeFocus
		|| isActiveSwitch.controlItem.activeFocus

	function save() {
		// The name is required: the field says so instead of sending an organization without a name
		if (generalPage.nameMissing) {
			nameInput.revealError()
			nameInput.forceActiveFocus()
			return
		}

		if (!isActiveSwitch.checked && generalPage.__shownIsActive) {
			ModalDialogManager.showConfirmationDialog(
				qsTr("Deactivate the organization?"),
				qsTr("The members cannot work in an inactive organization until it is activated again."),
				function(result) {
					if (result === Enums.yes)
						generalPage.__deactivate()
				}, true)
			return
		}

		generalPage.doUpdateModel()
	}

	function __deactivate() {
		generalPage.__deactivating = true
		AuthorizationController.setOrganizationClosedByUser(generalPage.tenantData.m_id,
			qsTr("The organization \"%1\" is inactive now. Choose it in the list of the spaces to activate it again.").arg(nameInput.text))
		generalPage.doUpdateModel()
	}

	function discardChanges() {
		nameInput.text = generalPage.model.m_name || ""
		descriptionInput.text = generalPage.model.m_description || ""
		isActiveSwitch.checked = generalPage.model.m_isActive === true
		generalPage.__takeShownFromModel()
	}

	// The creator picks the owner of a new organization; the owner holds every available permission
	function __selectOwner(userId, userName) {
		if (!generalPage.tenantData || userId === "")
			return
		// One change of the organization, sent by the editor as one update
		generalPage.tenantData.beginChanges()
		generalPage.tenantData.m_ownerId = userId
		generalPage.tenantData.m_ownerName = userName
		generalPage.tenantData.endChanges()
	}

	CustomScrollbar {
		z: parent.z + 1
		anchors.right: parent.right
		anchors.top: flickable.top
		anchors.bottom: flickable.bottom
		secondSize: Style.marginM
		targetItem: flickable
	}

	Flickable {
		id: flickable

		anchors.fill: parent
		anchors.topMargin: Style.marginXL
		contentHeight: mainColumn.height + Style.marginXL
		boundsBehavior: Flickable.StopAtBounds
		clip: true

		Column {
			id: mainColumn

			anchors.horizontalCenter: parent.horizontalCenter
			width: Math.min(parent.width - Style.marginXL * 2, Style.contentWidthMax)
			spacing: Style.marginM

			GroupHeaderView {
				width: parent.width
				title: qsTr("Organization")
			}

			NotBlankValidator {
				id: nameValidator
			}

			GroupElementView {
				width: parent.width

				TextInputElementView {
					id: nameInput
					objectName: "NameInput"

					name: qsTr("Name")
					isRequired: true
					showErrorWhenInvalid: true
					deferErrorUntilEdited: true
					errorText: qsTr("Enter the name of the organization")
					textInputValidator: nameValidator
					placeHolderText: qsTr("Enter the organization name")
					readOnly: !generalPage.__canEditName || generalPage.__commandInProgress

					onEditingFinished: {
						generalPage.__lastEditedField = nameInput
						if (generalPage.__isNewTenant && generalPage.model && generalPage.model.m_name !== nameInput.text)
							generalPage.doUpdateModel()
					}
				}

				TextInputElementView {
					id: descriptionInput
					objectName: "DescriptionInput"

					name: qsTr("Description")
					placeHolderText: qsTr("Enter the description")
					readOnly: !generalPage.__canEditDescription || generalPage.__commandInProgress

					onEditingFinished: {
						generalPage.__lastEditedField = descriptionInput
						if (generalPage.__isNewTenant && generalPage.model && generalPage.model.m_description !== descriptionInput.text)
							generalPage.doUpdateModel()
					}
				}

				TextElementView {
					id: parentText
					name: qsTr("Parent organization")
					text: generalPage.tenantData && generalPage.tenantData.m_parentTenantName ? generalPage.tenantData.m_parentTenantName : qsTr("No parent")
				}

				// Until the organization is saved the creator picks its owner; afterwards it is transferred on the Members page
				CollectionSelectElementView {
					id: ownerSelect
					visible: generalPage.__isNewTenant && generalPage.__canPickOwner
					name: qsTr("Owner")
					description: qsTr("The owner holds every available permission of the organization")
					commandId: ImtauthUsersSdlCommandIds.s_usersList
					fields: [UserItemDataTypeMetaInfo.s_id, UserItemDataTypeMetaInfo.s_name]
					titleField: UserItemDataTypeMetaInfo.s_name
					textFilterFieldIds: [UserItemDataTypeMetaInfo.s_name]
					sortByField: UserItemDataTypeMetaInfo.s_name
					placeHolderText: qsTr("You (the creator)")
					filterPlaceholder: qsTr("Search for a user")

					onItemSelected: {
						generalPage.__selectOwner(itemId, item ? item.title : "")
					}
				}

				TextElementView {
					id: ownerSelfText
					visible: generalPage.__isNewTenant && !generalPage.__canPickOwner
					name: qsTr("Owner")
					text: qsTr("You (the creator)")
					description: qsTr("You become the owner. The ownership can be transferred to a member on the Members page later.")
				}

				TextElementView {
					id: ownerText
					visible: !generalPage.__isNewTenant
					name: qsTr("Owner")
					text: generalPage.tenantData ? generalPage.tenantData.m_ownerName : ""
				}

				SwitchElementView {
					id: isActiveSwitch

					name: qsTr("Active")
					readOnly: !generalPage.__canEditIsActive || generalPage.__commandInProgress

					onCheckedChanged: {
						if (generalPage.__isNewTenant)
							generalPage.doUpdateModel()
					}
				}
			}

			// The changes of a stored organization are saved together, by one command
			Row {
				id: saveRow

				anchors.right: parent.right
				spacing: Style.spacingM
				visible: generalPage.hasUnsavedChanges || generalPage.__commandInProgress

				// Saved or discarded: the buttons go with the focus they had, the next one of the dialog must not get it.
				// The text typed may equal the saved one for a moment: a field with the focus is left alone
				onVisibleChanged: {
					if (saveRow.visible || !generalPage.visible || !generalPage.__lastEditedField)
						return
					if (!generalPage.__isFieldFocused)
						generalPage.__lastEditedField.forceActiveFocus()
					generalPage.__lastEditedField = null
				}

				Text {
					anchors.verticalCenter: parent.verticalCenter
					text: generalPage.__commandInProgress ? qsTr("Saving...") : qsTr("The changes are not saved")
					font.pixelSize: Style.fontSizeM
					color: Style.inactiveTextColor
				}

				Button {
					id: discardButton

					text: qsTr("Discard")
					enabled: !generalPage.__commandInProgress

					onClicked: {
						generalPage.discardChanges()
					}
				}

				Button {
					id: saveButton

					text: qsTr("Save")
					variant: "primary"
					enabled: !generalPage.__commandInProgress

					onClicked: {
						generalPage.save()
					}
				}
			}

			GroupHeaderView {
				objectName: "DangerActionsHeader"
				width: parent.width
				title: qsTr("Dangerous actions")
				visible: generalPage.hasDangerActions
			}

			GroupElementView {
				width: parent.width
				visible: generalPage.hasDangerActions

				ButtonElementView {
					name: qsTr("Leave organization")
					nameColor: Style.errorColor
					description: qsTr("You lose access to its data and contracts. You come back only with a new invitation.")
					text: qsTr("Leave…")
					buttonObjectName: "LeaveOrganizationButton"
					visible: generalPage.canLeave
					buttonEnabled: !generalPage.dangerActionsBusy
					onClicked: generalPage.leaveRequested()
				}

				ButtonElementView {
					name: qsTr("Remove organization")
					nameColor: Style.errorColor
					description: qsTr("Its members, roles, groups and contracts are removed. This cannot be undone.")
					text: qsTr("Remove…")
					variant: "danger"
					buttonObjectName: "RemoveOrganizationButton"
					visible: generalPage.canRemove
					buttonEnabled: !generalPage.dangerActionsBusy
					onClicked: generalPage.removeRequested()
				}
			}
		}
	}
}
