// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0

/*!
	\qmltype TagChip
	\inqmlmodule imtcolgui
	\brief A tag rendered as a colored pill, like a GitHub label.
*/
Rectangle {
	id: tagChipRoot
	objectName: "TagChip"

	property string tagName: ""

	//! Hex color without the leading '#'.
	property string tagColor: "ededed"
	property bool isSystem: false

	//! A collapsible chip is a plain circle until the mouse is over it.
	property bool collapsible: false

	//! A collapsible chip expands to the pill on hover. Otherwise it stays a circle.
	property bool expandOnHover: true

	//! A removable chip shows a cross on hover: at the right of the pill, or in the circle.
	property bool removable: false

	readonly property bool expanded: !tagChipRoot.collapsible || (tagChipRoot.expandOnHover && chipMouseArea.containsMouse)
	readonly property color textColor: tagChipRoot.isDarkColor(tagChipRoot.tagColor) ? "white" : "black"

	signal removeClicked()

	width: tagChipRoot.expanded ? chipRow.width + Style.paddingM * 2 : tagChipRoot.height
	height: chipText.height + Style.paddingS
	radius: height / 2
	color: "#" + tagChipRoot.tagColor
	border.width: 1
	border.color: Style.borderColor

	function isDarkColor(hexColor){
		if (hexColor.length !== 6){
			return false
		}

		var red = parseInt(hexColor.substring(0, 2), 16)
		var green = parseInt(hexColor.substring(2, 4), 16)
		var blue = parseInt(hexColor.substring(4, 6), 16)

		return (red * 299 + green * 587 + blue * 114) / 1000 < 150
	}

	MouseArea {
		id: chipMouseArea

		anchors.fill: parent
		hoverEnabled: tagChipRoot.collapsible || tagChipRoot.removable
		acceptedButtons: Qt.NoButton
	}

	Row {
		id: chipRow

		anchors.centerIn: parent
		spacing: Style.spacingXS
		visible: tagChipRoot.expanded

		BaseText {
			id: chipText

			text: tagChipRoot.isSystem ? tagChipRoot.tagName + " •" : tagChipRoot.tagName
			textFormat: Text.PlainText
			font.pixelSize: Style.fontSizeXS
			color: tagChipRoot.textColor
		}

		BaseText {
			id: removeText

			visible: tagChipRoot.removable && (!tagChipRoot.collapsible || chipMouseArea.containsMouse)
			text: "✕"
			font.pixelSize: Style.fontSizeXS
			color: tagChipRoot.textColor

			MouseArea {
				anchors.fill: parent
				anchors.margins: -2
				cursorShape: Qt.PointingHandCursor

				onClicked: {
					tagChipRoot.removeClicked()
				}
			}
		}
	}

	BaseText {
		id: circleRemoveText

		anchors.centerIn: parent
		visible: !tagChipRoot.expanded && tagChipRoot.removable && chipMouseArea.containsMouse
		text: "✕"
		font.pixelSize: Style.fontSizeXS
		color: tagChipRoot.textColor

		MouseArea {
			anchors.fill: parent
			anchors.margins: -4
			cursorShape: Qt.PointingHandCursor

			onClicked: {
				tagChipRoot.removeClicked()
			}
		}
	}
}
