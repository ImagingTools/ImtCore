// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import imtcontrols 1.0
import imtcolgui 1.0

/**
 * ReceivedGroupsPopup
 *
 * The groups of the organization getting what the partners give it under the contracts: the ticked ones are saved by Save,
 * no ticked group is nobody. With inheritText a button drops the choice, so the level above decides.
 */
FilterableSelectPopup {
	id: receivedGroupsPopup

	// What the ticked groups are, above the filter
	property string title: qsTr("Groups receiving the permissions")
	// The text of the button dropping the choice; empty hides it
	property string inheritText: ""
	property string acceptText: qsTr("Save")
	property var newSelection: []

	signal saveRequested(var groupIds)
	signal inheritRequested()

	itemWidth: Style.sizeHintS
	showCheckBox: true
	// Only the ids of the chosen groups are known: they are ticked in the one list
	showSelectedGroup: false
	filterPlaceholder: qsTr("Filter groups...")

	headerComponent: Component {
		BaseText {
			text: receivedGroupsPopup.title
			font.pixelSize: Style.fontSizeM
			font.bold: true
			elide: Text.ElideRight
		}
	}

	footerComponent: Component {
		Item {
			height: saveGroupsButton.height

			property Item keyboardItem: saveGroupsButton

			Button {
				id: inheritButton
				anchors.left: parent.left
				visible: receivedGroupsPopup.inheritText !== ""
				text: receivedGroupsPopup.inheritText
				onClicked: {
					receivedGroupsPopup.inheritRequested()
					receivedGroupsPopup.closePopup()
				}
			}

			Button {
				id: saveGroupsButton
				anchors.right: parent.right
				text: receivedGroupsPopup.acceptText
				variant: "primary"
				onClicked: {
					receivedGroupsPopup.saveRequested(receivedGroupsPopup.newSelection)
					receivedGroupsPopup.closePopup()
				}
			}
		}
	}

	// The parameters of openDialog are set after the popup is created
	onPreselectedIdsChanged: {
		receivedGroupsPopup.newSelection = receivedGroupsPopup.preselectedIds.slice()
	}

	onSelectionChanged: {
		receivedGroupsPopup.newSelection = selectedIds.slice()
	}
}
