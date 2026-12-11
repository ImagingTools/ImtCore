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
 * A row is chosen with one click and the dialog ends with Enums.ok; chosenTenantId is empty for the personal space.
 * Closed without a choice, the user enters the personal space and nothing is remembered.
 */
Dialog {
	id: choiceDialog

	width: Math.max(Style.sizeHintM, Math.min(ModalDialogManager.activeView.width - 100, Style.sizeHintL))

	title: qsTr("Choose an organization")

	// [{ id, name, role, isDelegated }]: the active organizations of the user
	property var organizations: []
	// The remembered organization is not among them any more
	property bool rememberedUnavailable: false

	property string chosenTenantId: ""
	property bool rememberChoice: false

	// [{ id, name, details, icon }]: the personal space first
	property var rows: []

	onStarted: {
		let list = [{ id: "", name: qsTr("Personal space"), details: qsTr("Your own documents"), icon: "Icons/Account" }]
		for (let i = 0; i < choiceDialog.organizations.length; i++) {
			let organization = choiceDialog.organizations[i]
			list.push({ id: organization.id, name: organization.name, details: choiceDialog.roleText(organization.role, organization.isDelegated), icon: "Icons/Organization" })
		}

		choiceDialog.rows = list
		addButton(Enums.cancel, qsTr("Cancel"), true)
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

	function choose(tenantId) {
		choiceDialog.chosenTenantId = tenantId
		choiceDialog.finished(Enums.ok)
	}

	contentComp: Component {
		Item {
			width: choiceDialog.width
			height: choiceColumn.height + 2 * Style.marginXL

			Column {
				id: choiceColumn

				anchors.top: parent.top
				anchors.topMargin: Style.marginXL
				anchors.left: parent.left
				anchors.leftMargin: Style.marginXL
				anchors.right: parent.right
				anchors.rightMargin: Style.marginXL

				spacing: Style.marginL

				BaseText {
					width: parent.width
					visible: choiceDialog.rememberedUnavailable
					text: qsTr("The organization you chose to enter on sign-in is no longer available to you. Choose again.")
					color: Style.textColor
					wrapMode: Text.WordWrap
				}

				Rectangle {
					width: parent.width
					height: Math.min(choiceList.contentHeight, 6 * Style.controlHeightL) + 2
					radius: Style.radiusM
					color: Style.baseColor
					border.width: 1
					border.color: Style.borderColor
					clip: true

					ListView {
						id: choiceList

						anchors.fill: parent
						anchors.margins: 1
						clip: true
						boundsBehavior: Flickable.StopAtBounds
						model: choiceDialog.rows

						delegate: Rectangle {
							id: choiceRow

							objectName: "OrganizationChoiceRow"

							width: choiceList.width
							height: Style.controlHeightL
							color: choiceRowMouseArea.containsMouse ? Style.hover : "transparent"

							MouseArea {
								id: choiceRowMouseArea

								anchors.fill: parent
								hoverEnabled: true
								cursorShape: Qt.PointingHandCursor

								onClicked: {
									choiceDialog.choose(modelData.id)
								}
							}

							Image {
								id: choiceIcon

								anchors.left: parent.left
								anchors.leftMargin: Style.marginM
								anchors.verticalCenter: parent.verticalCenter

								width: Style.menuPanelIconSize
								height: width
								sourceSize.width: width
								sourceSize.height: height
								source: "qrc:/" + Style.getIconPath(modelData.icon, Icon.State.On, Icon.Mode.Normal)
							}

							BaseText {
								anchors.left: choiceIcon.right
								anchors.leftMargin: Style.marginM
								anchors.right: detailsText.left
								anchors.rightMargin: Style.marginM
								anchors.verticalCenter: parent.verticalCenter
								text: modelData.name
								elide: Text.ElideRight
							}

							BaseText {
								id: detailsText

								anchors.right: parent.right
								anchors.rightMargin: Style.marginM
								anchors.verticalCenter: parent.verticalCenter
								text: modelData.details
								color: Style.inactiveTextColor
								font.pixelSize: Style.fontSizeS
							}
						}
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
