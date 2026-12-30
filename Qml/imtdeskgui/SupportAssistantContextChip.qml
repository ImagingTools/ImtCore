// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.15
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0

/**
 * Shows what SupportAssistant attaches to the request: "📎 Device: AB-12  on page Devices".
 * The item can be removed with the cross; the page is always attached.
 */
Item {
	id: root

	property string label: ""
	property string hint: ""
	property bool removable: false

	signal removeClicked()

	function escapeHtml(text){
		return String(text).replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;")
	}

	height: Style.buttonHeightS

	Rectangle {
		id: chip
		height: parent.height
		width: Math.min(root.width, chipRow.implicitWidth + 2 * Style.marginM)
		radius: height / 2
		color: Style.backgroundColor
		border.width: 1
		border.color: Style.borderColor

		Row {
			id: chipRow
			x: Style.marginM
			anchors.verticalCenter: parent.verticalCenter
			spacing: Style.marginXS

			Image {
				anchors.verticalCenter: parent.verticalCenter
				width: Style.iconSizeS
				height: Style.iconSizeS
				sourceSize.width: width
				sourceSize.height: height
				source: "qrc:/" + Style.getIconPath("Icons/Attachment", Icon.State.On, Icon.Mode.Normal)
			}

			// Name in bold, the page after it in grey; one text, so it is cut with "…" as a whole.
			Text {
				id: labelText
				anchors.verticalCenter: parent.verticalCenter
				width: Math.min(implicitWidth, Math.max(Style.iconSizeXL, root.width - (root.removable ? removeButton.width + chipRow.spacing : 0) - 2 * Style.marginM - Style.iconSizeS - chipRow.spacing))
				text: "<b>" + root.escapeHtml(root.label) + "</b>"
					+ (root.hint !== "" ? "&nbsp;&nbsp;<font color=\"" + Style.inactiveTextColor + "\">" + root.escapeHtml(root.hint) + "</font>" : "")
				textFormat: Text.StyledText
				font.pixelSize: Style.fontSizeS
				font.family: Style.fontFamily
				color: Style.textColor
				elide: Text.ElideRight
			}

			Rectangle {
				id: removeButton
				anchors.verticalCenter: parent.verticalCenter
				visible: root.removable
				width: Style.iconSizeM
				height: Style.iconSizeM
				radius: width / 2
				color: removeMouse.containsMouse ? Style.selectedColor : "transparent"

				Image {
					anchors.centerIn: parent
					width: Style.iconSizeXXS
					height: Style.iconSizeXXS
					sourceSize.width: width
					sourceSize.height: height
					source: "qrc:/" + Style.getIconPath("Icons/Close", Icon.State.On, Icon.Mode.Normal)
				}

				ClickArea {
					id: removeMouse
					anchors.fill: parent
					radius: parent.radius
					onClicked: root.removeClicked()
				}
			}
		}
	}
}
