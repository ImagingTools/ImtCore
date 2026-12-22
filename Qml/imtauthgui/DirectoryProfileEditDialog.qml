// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.15
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtauthgui 1.0

/**
 * DirectoryProfileEditDialog
 *
 * Changes what the organization tells the others in the directory: about it, its industry, country, website
 * and the roles it offers. The visibility switches stay on the page. The dialog stays open until the server
 * has stored the profile, a refused one is shown and can be corrected. A website that is no address is not saved,
 * and changes are not dropped without a question.
 */
Dialog {
	id: editDialog

	// Up to 1000 px, narrower windows get the dialog at their width less the margins
	width: Math.min(ModalDialogManager.activeView.width - 2 * Style.marginXL, Style.sizeHintXXXL)
	title: qsTr("Profile in the directory")
	notClosingButtons: Enums.save | Enums.cancel

	property string tenantId: ""
	// ContractsApiClient
	property var contractsApiClient: null
	// The profile as saved: isListed, acceptsInvitationsFromUnknown, description, industry, country, website, offeredRoleIds
	property var profile: ({})

	property bool __isSaving: false

	// The parameters of openDialog are set after the dialog is created: it is set up when it starts
	onStarted: {
		addButton(Enums.save, qsTr("Save profile"), true, false, "primary")
		addButton(Enums.cancel, qsTr("Cancel"), true)
		if (editDialog.contentItem)
			editDialog.contentItem.init()
	}

	onFinished: {
		var content = editDialog.contentItem
		if (buttonId == Enums.cancel) {
			editDialog.requestClose(function(closed) {
				if (closed)
					editDialog.closeNow()
			})
			return
		}
		if (buttonId != Enums.save || !content || editDialog.__isSaving || !editDialog.contractsApiClient)
			return
		if (!content.isValid()) {
			content.revealErrors()
			return
		}
		var profile = content.result()
		editDialog.__isSaving = true
		editDialog.buttons.setButtonState(Enums.save, false)
		editDialog.contractsApiClient.setDirectoryProfile(editDialog.tenantId, profile)
	}

	// Changes are dropped only on the answer Yes
	function requestClose(callback) {
		var content = editDialog.contentItem
		if (!content || !content.isChanged()) {
			callback(true)
			return
		}
		ModalDialogManager.showConfirmationDialog(qsTr("Unsaved changes"), qsTr("The changes of the profile are not saved. Close it and lose them?"), function(result) {
			callback(result === Enums.yes)
		}, false, true)
	}

	function closeNow() {
		editDialog.notClosingButtons = 0
		editDialog.finished(Enums.close)
	}

	Connections {
		target: editDialog.contractsApiClient

		function onDirectoryProfileSaved() {
			if (!editDialog.__isSaving)
				return
			editDialog.__isSaving = false
			editDialog.closeNow()
		}

		function onCommandFailed(command, errorMessage) {
			if (command !== "SetDirectoryProfile" || !editDialog.__isSaving)
				return
			editDialog.__isSaving = false
			if (editDialog.buttons)
				editDialog.buttons.setButtonState(Enums.save, true)
		}
	}

	contentComp: Component {
		Item {
			id: editContent

			width: editDialog.width
			height: Math.min(editColumn.height + 2 * Style.marginXL, ModalDialogManager.activeView.height - 200)

			property var __offeredRoleIds: (editDialog.profile.offeredRoleIds || []).slice()
			property var __roleRows: []

			function init() {
				descriptionInput.text = editDialog.profile.description || ""
				industryInput.text = editDialog.profile.industry || ""
				countryInput.text = editDialog.profile.country || ""
				websiteInput.text = editDialog.profile.website || ""
				editContent.__fillRoles()
			}

			// An address typed without a scheme gets https://
			function __website() {
				var website = websiteInput.text.trim()
				if (website === "" || website.indexOf("http://") === 0 || website.indexOf("https://") === 0)
					return website
				return "https://" + website
			}

			function isValid() {
				return websiteInput.acceptableInput && !descriptionInput.isTooLong
			}

			// A text that is too long shows its error as it is typed
			function revealErrors() {
				websiteInput.revealError()
			}

			// Something differs from the saved profile
			function isChanged() {
				var current = editContent.result()
				var saved = editDialog.profile
				var savedRoles = (saved.offeredRoleIds || []).slice().sort()
				var currentRoles = current.offeredRoleIds.slice().sort()
				return current.description !== (saved.description || "")
					|| current.industry !== (saved.industry || "")
					|| current.country !== (saved.country || "")
					|| current.website !== (saved.website || "")
					|| JSON.stringify(currentRoles) !== JSON.stringify(savedRoles)
			}

			// The whole profile with the visibility of the saved one
			function result() {
				return {"isListed": editDialog.profile.isListed === true,
						"acceptsInvitationsFromUnknown": editDialog.profile.acceptsInvitationsFromUnknown === true,
						"description": descriptionInput.text.trim(),
						"industry": industryInput.text.trim(),
						"country": countryInput.text.trim(),
						"website": editContent.__website(),
						"offeredRoleIds": editContent.__offeredRoleIds}
			}

			function __fillRoles() {
				var rows = []
				var roles = editDialog.contractsApiClient ? editDialog.contractsApiClient.partyRoles : []
				for (var i = 0; i < roles.length; i++) {
					if (roles[i].isPartyRole && !roles[i].isArchived)
						rows.push({"id": roles[i].roleId, "name": roles[i].name, "description": roles[i].description || "",
								   "isOffered": editContent.__offeredRoleIds.indexOf(roles[i].roleId) >= 0})
				}
				editContent.__roleRows = rows
			}

			function setRoleOffered(roleId, isOffered) {
				var ids = []
				for (var i = 0; i < editContent.__offeredRoleIds.length; i++) {
					if (editContent.__offeredRoleIds[i] !== roleId)
						ids.push(editContent.__offeredRoleIds[i])
				}
				if (isOffered)
					ids.push(roleId)
				editContent.__offeredRoleIds = ids
			}

			CustomScrollbar {
				z: editFlickable.z + 1
				anchors.right: parent.right
				anchors.top: editFlickable.top
				anchors.bottom: editFlickable.bottom
				secondSize: Style.marginM
				targetItem: editFlickable
			}

			Flickable {
				id: editFlickable

				anchors.fill: parent
				anchors.topMargin: Style.marginXL
				anchors.bottomMargin: Style.marginXL
				contentHeight: editColumn.height
				boundsBehavior: Flickable.StopAtBounds
				clip: true

				Column {
					id: editColumn

					anchors.left: parent.left
					anchors.leftMargin: Style.marginXL
					anchors.right: parent.right
					anchors.rightMargin: Style.marginXL

					spacing: Style.marginM

					BaseText {
						width: parent.width
						wrapMode: Text.WordWrap
						text: qsTr("The others see this in the search and choose a partner by it. The members and the contracts of the organization stay hidden.")
						font.pixelSize: Style.fontSizeS
						color: Style.inactiveTextColor
					}

					// A host with a dot, with or without the scheme and a path; empty is no website
					RegularExpressionValidator {
						id: websiteValidator
						regularExpression: /^$|^(https?:\/\/)?[^\s\/.:]+(\.[^\s\/.:]+)+(:\d+)?(\/\S*)?$/
					}

					GroupElementView {
						width: parent.width

						// Several lines. A pasted text that is too long is not cut: it is refused until it is shortened
						ElementView {
							id: descriptionInput
							objectName: "ProfileAbout"

							// The length the server takes
							readonly property int maximumLength: 2000
							property string text: ""
							readonly property int textLength: descriptionInput.text.trim().length
							readonly property bool isTooLong: descriptionInput.textLength > descriptionInput.maximumLength

							name: qsTr("About the organization")
							description: (descriptionInput.isTooLong ? qsTr("Too long: %1 of %2") : qsTr("%1 of %2"))
								.arg(descriptionInput.textLength).arg(descriptionInput.maximumLength)
							descriptionColor: descriptionInput.isTooLong ? Style.errorTextColor : Style.inactiveTextColor

							onTextChanged: {
								descriptionInput.showText()
							}

							onControlItemChanged: {
								descriptionInput.showText()
							}

							function showText() {
								if (descriptionInput.controlItem && descriptionInput.controlItem.text !== descriptionInput.text)
									descriptionInput.controlItem.text = descriptionInput.text
							}

							controlComp: Component {
								TextEditCustom {
									id: descriptionEdit
									objectName: "ProfileAboutText"
									width: descriptionInput.fittedControlWidth
									height: 5 * Style.controlHeightS
									isDinamicHeight: false
									placeHolderText: qsTr("What the organization does, in a sentence or two")
									onTextChanged: {
										if (descriptionInput.text !== descriptionEdit.text)
											descriptionInput.text = descriptionEdit.text
									}
								}
							}
						}

						TextInputElementView {
							id: industryInput
							name: qsTr("Industry")
							placeHolderText: qsTr("e.g. Logistics")
							maximumLength: 200
						}

						TextInputElementView {
							id: countryInput
							name: qsTr("Country")
							placeHolderText: qsTr("e.g. Germany")
							maximumLength: 100
						}

						TextInputElementView {
							id: websiteInput
							objectName: "ProfileWebsite"
							textInputValidator: websiteValidator
							showErrorWhenInvalid: true
							deferErrorUntilEdited: true
							errorText: qsTr("Enter the address of the site, e.g. example.com")
							name: qsTr("Website")
							placeHolderText: qsTr("e.g. example.com")
							description: qsTr("https:// is added when the address has no scheme")
							maximumLength: 500
						}
					}

					BaseText {
						width: parent.width
						wrapMode: Text.WordWrap
						text: qsTr("The roles the organization offers, e.g. Supplier: they help the others choose a role for you in a contract.")
						font.pixelSize: Style.fontSizeS
						color: Style.inactiveTextColor
					}

					Table {
						id: rolesTable

						width: parent.width
						height: rolesTable.headerHeight + rolesTable.contentHeight

						selectable: false
						canMoveColumns: true
						elements: editContent.__roleRows
					}
				}
			}

			TableHeaders {
				id: rolesHeaders

				Component.onCompleted: {
					addHeader("isOffered", qsTr("Offered"), false, false)
					addHeader("name", qsTr("Role"), false, false)
					addHeader("description", qsTr("Description"), false, false)
					rolesTable.setColumnContentById("isOffered", offeredCellComp)
					rolesTable.headers = rolesHeaders

					// The check box needs a narrow column, the description the widest one
					rolesTable.setWidth()
					let offeredIndex = rolesTable.getHeaderIndex("isOffered")
					let descriptionIndex = rolesTable.getHeaderIndex("description")
					if (offeredIndex >= 0 && descriptionIndex >= 0 && rolesTable.widthDecorator.getItemsCount() > Math.max(offeredIndex, descriptionIndex)){
						rolesTable.widthDecorator.setData("WidthPercent", 15, offeredIndex)
						rolesTable.widthDecorator.setData("WidthPercent", 55, descriptionIndex)
						rolesTable.setWidth()
					}
				}
			}

			Component {
				id: offeredCellComp

				TableCellDelegateBase {
					id: offeredCell

					readonly property var rowData: offeredCell.getRowData()

					CheckBox {
						anchors.verticalCenter: parent.verticalCenter
						anchors.left: parent.left
						anchors.leftMargin: Style.marginM
						checkState: offeredCell.rowData && offeredCell.rowData.isOffered ? Qt.Checked : Qt.Unchecked
						onCheckStateChanged: {
							if (offeredCell.rowData)
								editContent.setRoleOffered(offeredCell.rowData.id, checkState === Qt.Checked)
						}
					}
				}
			}
		}
	}
}
