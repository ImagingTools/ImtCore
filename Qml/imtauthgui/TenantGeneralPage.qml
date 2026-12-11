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

	readonly property bool __canEditName: generalPage.stateManager
		? (generalPage.stateManager.isNewTenant || generalPage.stateManager.canChangeOrganizationName)
		: false
	readonly property bool __canEditDescription: generalPage.stateManager
		? (generalPage.stateManager.isNewTenant || generalPage.stateManager.canChangeOrganizationDescription)
		: false
	readonly property bool __canEditIsActive: generalPage.stateManager
		? (generalPage.stateManager.isNewTenant || generalPage.stateManager.canEditOrganization)
		: false
	readonly property bool __canEditContacts: generalPage.stateManager
		? (generalPage.stateManager.isNewTenant || generalPage.stateManager.canEditOrganization)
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
	// The address and the contacts as last shown: {country, postalCode, city, street, email, website}
	property var __shownContacts: ({})
	// The fields of the address and the contacts, named as in the model (m_<field>)
	readonly property var __contactInputs: ({
		"country": countryInput,
		"postalCode": postalCodeInput,
		"city": cityInput,
		"street": streetInput,
		"email": emailInput,
		"website": websiteInput
	})

	function __contactsChanged() {
		for (let field in generalPage.__contactInputs) {
			if (generalPage.__contactInputs[field].text !== (generalPage.__shownContacts[field] || ""))
				return true
		}
		return false
	}

	function __modelValue(field) {
		let value = generalPage.model ? generalPage.model["m_" + field] : ""
		return value ? String(value) : ""
	}
	readonly property bool hasUnsavedChanges: !generalPage.__isNewTenant
		&& (nameInput.text !== generalPage.__shownName
			|| descriptionInput.text !== generalPage.__shownDescription
			|| isActiveSwitch.checked !== generalPage.__shownIsActive
			|| generalPage.__contactsChanged())
	// The required name is empty in the form, once the form shows the organization
	readonly property bool nameMissing: generalPage.model !== null && generalPage.model !== undefined && nameInput.text.trim() === ""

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
		let shownContacts = {}
		for (let field in generalPage.__contactInputs)
			shownContacts[field] = generalPage.__modelValue(field)
		generalPage.__shownContacts = shownContacts
	}

	function __showContactsFromModel() {
		for (let field in generalPage.__contactInputs)
			generalPage.__contactInputs[field].text = generalPage.__modelValue(field)
	}

	function updateGui() {
		// A change of the organization from elsewhere does not overwrite the changes of the form
		if (!generalPage.hasUnsavedChanges) {
			nameInput.text = generalPage.model.m_name || ""
			descriptionInput.text = generalPage.model.m_description || ""
			isActiveSwitch.checked = generalPage.model.m_isActive === true
			generalPage.__showContactsFromModel()
			generalPage.__takeShownFromModel()
		}

		if (generalPage.__isNewTenant && generalPage.tenantData) {
			ownerSelect.selectedId = generalPage.tenantData.m_ownerId
			ownerSelect.selectedText = generalPage.tenantData.m_ownerName
		}
	}

	function updateModel() {
		generalPage.model.m_name = nameInput.text
		generalPage.model.m_description = descriptionInput.text
		generalPage.model.m_isActive = isActiveSwitch.checked
		for (let field in generalPage.__contactInputs)
			generalPage.model["m_" + field] = generalPage.__contactInputs[field].text.trim()
	}

	function save() {
		if (!isActiveSwitch.checked && generalPage.__shownIsActive) {
			ModalDialogManager.showConfirmationDialog(
				qsTr("Deactivate the organization?"),
				qsTr("The members cannot work in an inactive organization until it is activated again."),
				function(result) {
					if (result === Enums.yes)
						generalPage.doUpdateModel()
				})
			return
		}

		generalPage.doUpdateModel()
	}

	function discardChanges() {
		nameInput.text = generalPage.model.m_name || ""
		descriptionInput.text = generalPage.model.m_description || ""
		isActiveSwitch.checked = generalPage.model.m_isActive === true
		generalPage.__showContactsFromModel()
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

			GroupElementView {
				width: parent.width

				TextInputElementView {
					id: nameInput

					name: qsTr("Name")
					isRequired: true
					placeHolderText: qsTr("Enter the organization name")
					readOnly: !generalPage.__canEditName || generalPage.__commandInProgress

					onEditingFinished: {
						if (generalPage.__isNewTenant && generalPage.model && generalPage.model.m_name !== nameInput.text)
							generalPage.doUpdateModel()
					}
				}

				TextInputElementView {
					id: descriptionInput

					name: qsTr("Description")
					placeHolderText: qsTr("Enter the description")
					readOnly: !generalPage.__canEditDescription || generalPage.__commandInProgress

					onEditingFinished: {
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

			GroupHeaderView {
				width: parent.width
				title: qsTr("Address and contacts")
			}

			GroupElementView {
				width: parent.width

				TextInputElementView {
					id: countryInput
					objectName: "CountryInput"

					name: qsTr("Country")
					placeHolderText: qsTr("Enter the country")
					readOnly: !generalPage.__canEditContacts || generalPage.__commandInProgress

					onEditingFinished: {
						if (generalPage.__isNewTenant && generalPage.model && generalPage.__modelValue("country") !== countryInput.text.trim())
							generalPage.doUpdateModel()
					}
				}

				TextInputElementView {
					id: postalCodeInput
					objectName: "PostalCodeInput"

					name: qsTr("Postal code")
					placeHolderText: qsTr("Enter the postal code")
					readOnly: !generalPage.__canEditContacts || generalPage.__commandInProgress

					onEditingFinished: {
						if (generalPage.__isNewTenant && generalPage.model && generalPage.__modelValue("postalCode") !== postalCodeInput.text.trim())
							generalPage.doUpdateModel()
					}
				}

				TextInputElementView {
					id: cityInput
					objectName: "CityInput"

					name: qsTr("City")
					placeHolderText: qsTr("Enter the city")
					readOnly: !generalPage.__canEditContacts || generalPage.__commandInProgress

					onEditingFinished: {
						if (generalPage.__isNewTenant && generalPage.model && generalPage.__modelValue("city") !== cityInput.text.trim())
							generalPage.doUpdateModel()
					}
				}

				TextInputElementView {
					id: streetInput
					objectName: "StreetInput"

					name: qsTr("Street")
					placeHolderText: qsTr("Enter the street and the house number")
					readOnly: !generalPage.__canEditContacts || generalPage.__commandInProgress

					onEditingFinished: {
						if (generalPage.__isNewTenant && generalPage.model && generalPage.__modelValue("street") !== streetInput.text.trim())
							generalPage.doUpdateModel()
					}
				}

				TextInputElementView {
					id: emailInput
					objectName: "EmailInput"

					name: qsTr("Email")
					placeHolderText: qsTr("Enter the email")
					readOnly: !generalPage.__canEditContacts || generalPage.__commandInProgress

					onEditingFinished: {
						if (generalPage.__isNewTenant && generalPage.model && generalPage.__modelValue("email") !== emailInput.text.trim())
							generalPage.doUpdateModel()
					}
				}

				TextInputElementView {
					id: websiteInput
					objectName: "WebsiteInput"

					name: qsTr("Website")
					placeHolderText: qsTr("Enter the website")
					readOnly: !generalPage.__canEditContacts || generalPage.__commandInProgress

					onEditingFinished: {
						if (generalPage.__isNewTenant && generalPage.model && generalPage.__modelValue("website") !== websiteInput.text.trim())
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
		}
	}
}
