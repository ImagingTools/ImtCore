// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0

/**
 * OrganizationChoiceDialog
 *
 * Asked after a sign-in: the organization to work in, or the personal space.
 * A row is selected with a click and entered with Continue (or a double click, or Enter); the personal space is selected first.
 * The dialog ends with Enums.ok and chosenTenantId, empty for the personal space.
 * Closed without a choice, the user enters the personal space and nothing is remembered.
 * With many organizations a search field filters the list, which scrolls.
 */
Dialog {
	id: choiceDialog

	width: Math.min(ModalDialogManager.activeView.width - 2 * Style.marginM, Style.sizeHintL)

	title: qsTr("Where would you like to work?")

	// [{ id, name, role, isDelegated, icon }]: the active organizations of the user
	property var organizations: []
	// The remembered organization is not among them any more
	property bool rememberedUnavailable: false

	// The selected row: empty for the personal space
	property string chosenTenantId: ""
	property bool rememberChoice: false

	// The search field is shown from this number of organizations
	property int searchFromCount: 7
	// The list scrolls beyond this number of rows
	property int visibleRowCount: 6
	readonly property int availableHeight: ModalDialogManager.activeView ? ModalDialogManager.activeView.height - Style.sizeHintS : Style.sizeHintS
	readonly property int rowsThatFit: Math.max(1, Math.floor(choiceDialog.availableHeight / choiceDialog.rowHeight))
	readonly property int rowHeight: Style.controlHeightL + Style.marginL

	// [{ id, name, details, icon }]: the personal space first
	property var rows: []
	// The rows that match the search
	property var shownRows: []
	property string searchText: ""

	onStarted: {
		let list = [{ id: "" }]
		for (let i = 0; i < choiceDialog.organizations.length; i++) {
			let organization = choiceDialog.organizations[i]
			list.push({ id: organization.id, name: organization.name, details: choiceDialog.roleText(organization.role, organization.isDelegated),
						icon: organization.icon || "" })
		}

		choiceDialog.rows = list
		choiceDialog.updateShownRows()
		addButton(Enums.ok, qsTr("Continue"), true, false, "primary")
		addButton(Enums.cancel, qsTr("Cancel"), true)
		if (choiceDialog.contentItem)
			Qt.callLater(choiceDialog.contentItem.focusInput)
	}

	onSearchTextChanged: {
		choiceDialog.updateShownRows()
	}

	// The server names the relation in English: Owner, Creator, Member
	function roleText(role, isDelegated) {
		if (isDelegated)
			return qsTr("Delegated")
		if (role === "Owner")
			return qsTr("Owner")
		if (role === "Creator")
			return qsTr("Creator")
		return qsTr("Member")
	}

	// The personal space stays in the list; a selected row that no longer matches gives way to the first match
	function updateShownRows() {
		let text = choiceDialog.searchText.trim().toLowerCase()
		let list = []
		let selectedShown = false
		for (let i = 0; i < choiceDialog.rows.length; i++) {
			let row = choiceDialog.rows[i]
			if (row.id === "" || text === "" || row.name.toLowerCase().indexOf(text) >= 0) {
				list.push(row)
				if (row.id === choiceDialog.chosenTenantId)
					selectedShown = true
			}
		}

		choiceDialog.shownRows = list
		if (!selectedShown || (text !== "" && choiceDialog.chosenTenantId === "" && list.length > 1))
			choiceDialog.chosenTenantId = list.length > 1 ? list[1].id : ""
	}

	function shownIndexOf(tenantId) {
		for (let i = 0; i < choiceDialog.shownRows.length; i++) {
			if (choiceDialog.shownRows[i].id === tenantId)
				return i
		}

		return -1
	}

	// step: -1 up, 1 down
	function moveSelection(step) {
		let index = choiceDialog.shownIndexOf(choiceDialog.chosenTenantId) + step
		if (index < 0 || index >= choiceDialog.shownRows.length)
			return

		choiceDialog.chosenTenantId = choiceDialog.shownRows[index].id
		if (choiceDialog.contentItem)
			choiceDialog.contentItem.showRow(index)
	}

	function confirm() {
		choiceDialog.finished(Enums.ok)
	}

	contentComp: Component {
		Item {
			id: choiceContent

			width: choiceDialog.width
			height: choiceColumn.height + 2 * Style.marginXL
			// The arrows choose a row here; with a search field they do it there
			activeFocusOnTab: !searchField.visible

			// The keyboard goes to the search, or to the list without one, once the dialog is shown
			Component.onCompleted: {
				Qt.callLater(choiceContent.focusInput)
			}

			function focusInput() {
				if (searchField.visible)
					searchField.forceInputFocus()
				else
					choiceContent.forceActiveFocus()
			}

			function showRow(index) {
				if (index > 0)
					choiceList.positionViewAtIndex(index - 1, ListView.Contain)
			}

			Keys.onUpPressed: {
				choiceDialog.moveSelection(-1)
			}

			Keys.onDownPressed: {
				choiceDialog.moveSelection(1)
			}

			Keys.onReturnPressed: {
				choiceDialog.confirm()
			}

			Keys.onEnterPressed: {
				choiceDialog.confirm()
			}

			Column {
				id: choiceColumn

				anchors.top: parent.top
				anchors.topMargin: Style.marginXL
				anchors.left: parent.left
				anchors.leftMargin: Style.marginXL
				anchors.right: parent.right
				anchors.rightMargin: Style.marginXL

				spacing: Style.marginS

				BaseText {
					width: parent.width
					visible: choiceDialog.rememberedUnavailable
					text: qsTr("The organization you chose to enter on sign-in is no longer available to you. Choose again.")
					color: Style.textColor
					wrapMode: Text.WordWrap
				}

				// The mark of a selected row is narrower than the row: it lines up with the texts around it
				WorkspaceRow {
					id: personalRow
					x: -Style.marginXS
					width: choiceColumn.width + 2 * Style.marginXS
					name: qsTr("Personal space")
					detail: qsTr("My documents and contracts")
					selected: choiceDialog.chosenTenantId === ""
					highlighted: personalArea.containsMouse

					MouseArea {
						id: personalArea
						anchors.fill: parent
						hoverEnabled: true
						cursorShape: Qt.PointingHandCursor

						onClicked: {
							choiceDialog.chosenTenantId = ""
						}

						onDoubleClicked: {
							choiceDialog.chosenTenantId = ""
							choiceDialog.confirm()
						}
					}

					FocusRing {
						anchors.leftMargin: Style.marginXS
						anchors.rightMargin: Style.marginXS
						radius: Style.marginM
						active: choiceContent.activeFocus && personalRow.selected
					}
				}

				BaseText {
					width: choiceColumn.width
					text: qsTr("Organizations")
					color: Style.subtitleColor
					font.pixelSize: Style.fontSizeS
				}

				CustomTextField {
					id: searchField

					objectName: "OrganizationSearchField"

					width: parent.width
					height: Style.controlHeightM
					visible: choiceDialog.organizations.length >= choiceDialog.searchFromCount
					placeHolderText: qsTr("Find an organization")

					onTextChanged: {
						choiceDialog.searchText = searchField.text
					}

					onAccepted: {
						choiceDialog.confirm()
					}

					Keys.onUpPressed: {
						choiceDialog.moveSelection(-1)
					}

					Keys.onDownPressed: {
						choiceDialog.moveSelection(1)
					}
				}

				Item {
					x: -Style.marginXS
					width: choiceColumn.width + 2 * Style.marginXS
					// Sized by the whole list, not by the rows the search leaves: the dialog never changes its height
					height: Math.min(choiceDialog.organizations.length, choiceDialog.visibleRowCount, choiceDialog.rowsThatFit) * choiceDialog.rowHeight

					ListView {
						id: choiceList

						anchors.fill: parent
						clip: true
						boundsBehavior: Flickable.StopAtBounds
						model: choiceDialog.shownRows.slice(1)

						delegate: WorkspaceRow {
							id: choiceRow

							objectName: "OrganizationChoiceRow"

							tenantId: modelData.id
							name: modelData.name
							icon: modelData.icon
							detail: modelData.details
							selected: modelData.id === choiceDialog.chosenTenantId
							highlighted: choiceRowMouseArea.containsMouse
							width: choiceList.width
							height: choiceDialog.rowHeight

							MouseArea {
								id: choiceRowMouseArea

								anchors.fill: parent
								hoverEnabled: true
								cursorShape: Qt.PointingHandCursor

								onClicked: {
									choiceDialog.chosenTenantId = modelData.id
								}

								onDoubleClicked: {
									choiceDialog.chosenTenantId = modelData.id
									choiceDialog.confirm()
								}
							}

							FocusRing {
								anchors.leftMargin: Style.marginXS
								anchors.rightMargin: Style.marginXS
								radius: Style.marginM
								active: choiceContent.activeFocus && choiceRow.selected
							}
						}
					}

					CustomScrollbar {
						id: scrollbar

						z: parent.z + 1
						anchors.right: parent.right
						anchors.top: parent.top
						anchors.bottom: parent.bottom
						secondSize: Style.marginM
						targetItem: choiceList
						// Only the matching organizations scroll.
						visible: choiceList.contentHeight > choiceList.height
					}

					// Inside the list: the message does not change the height of the dialog
					BaseText {
						anchors.top: parent.top
						anchors.topMargin: Style.marginM
						anchors.left: parent.left
						anchors.leftMargin: Style.marginM
						anchors.right: parent.right
						anchors.rightMargin: Style.marginM
						visible: choiceDialog.shownRows.length === 1 && choiceDialog.searchText.trim() !== ""
						text: qsTr("No organization matches the search")
						color: Style.inactiveTextColor
						font.pixelSize: Style.fontSizeS
						elide: Text.ElideRight
					}
				}

				CheckBox {
					id: rememberCheckBox

					objectName: "RememberOrganizationCheckBox"
					checkState: Qt.Unchecked
					text: qsTr("Remember my choice on this device")

					onCheckStateChanged: {
						choiceDialog.rememberChoice = rememberCheckBox.checkState === Qt.Checked
					}
				}
			}
		}
	}
}
