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

	readonly property bool hovered: chipMouseArea.containsMouse

	readonly property bool expanded: !tagChipRoot.collapsible || (tagChipRoot.expandOnHover && tagChipRoot.hovered)
	readonly property color textColor: tagChipRoot.isDarkColor(tagChipRoot.tagColor) ? "white" : "black"

	signal removeClicked()

	width: tagChipRoot.expanded ? chipRow.width + Style.paddingM * 2 : tagChipRoot.height
	height: chipText.height + Style.paddingS
	radius: height / 2
	color: "#" + tagChipRoot.tagColor
	border.width: 1
	border.color: Qt.darker(tagChipRoot.color, 1.25)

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
		hoverEnabled: true
		acceptedButtons: Qt.NoButton

		onContainsMouseChanged: {
			if (containsMouse && !tagChipRoot.expanded && tagChipRoot.tagName !== ""){
				if (!chipTooltip.openST){
					var chipPoint = tagChipRoot.mapToItem(null, tagChipRoot.width / 2, 0)
					var tipX = Number(chipPoint.x) - chipTooltip.tooltipWidth / 2
					var tipY = Number(chipPoint.y) - chipTooltip.componentHeight - Style.spacingXS
					if (tipY < 0){
						tipY = Number(chipPoint.y) + tagChipRoot.height + Style.spacingXS
					}
					chipTooltip.open(Math.max(0, tipX), tipY)
				}
			}
			else{
				chipTooltip.hide()
			}
		}
	}

	CustomTooltip {
		id: chipTooltip

		text: tagChipRoot.tagName
		fitToTextWidth: true
		fitToHCenter: true
	}

	Row {
		id: chipRow

		anchors.centerIn: parent
		spacing: spaceProbe.width
		visible: tagChipRoot.expanded

		BaseText {
			id: chipText

			text: tagChipRoot.tagName
			textFormat: Text.PlainText
			font.pixelSize: Style.fontSizeXS
			color: tagChipRoot.textColor
		}

		//! The marker slot is as wide as the widest of its glyphs, so the dot of a system tag and
		//! the cross shown on hover take the same place and the chip does not change its width.
		Item {
			id: markerSlot

			visible: tagChipRoot.isSystem || tagChipRoot.removable
			width: Math.max(tagChipRoot.isSystem ? dotText.implicitWidth : 0, tagChipRoot.removable ? removeText.implicitWidth : 0)
			height: chipText.height

			BaseText {
				id: dotText

				anchors.centerIn: parent
				visible: tagChipRoot.isSystem && !(tagChipRoot.removable && tagChipRoot.hovered)
				text: "•"
				font.pixelSize: Style.fontSizeXS
				color: tagChipRoot.textColor
			}

			BaseText {
				id: removeText

				anchors.centerIn: parent
				visible: tagChipRoot.removable && tagChipRoot.hovered
				text: "✕"
				font.pixelSize: Style.fontSizeXS
				color: tagChipRoot.textColor
			}

			MouseArea {
				anchors.fill: parent
				anchors.margins: -Style.spacingXXS
				cursorShape: Qt.PointingHandCursor
				enabled: tagChipRoot.removable && tagChipRoot.hovered

				onClicked: {
					tagChipRoot.removeClicked()
				}
			}
		}
	}

	BaseText {
		id: spaceProbe

		visible: false
		text: " "
		font.pixelSize: Style.fontSizeXS
	}

	BaseText {
		id: circleRemoveText

		anchors.centerIn: parent
		visible: !tagChipRoot.expanded && tagChipRoot.removable && tagChipRoot.hovered
		text: "✕"
		font.pixelSize: Style.fontSizeXS
		color: tagChipRoot.textColor

		MouseArea {
			anchors.fill: parent
			anchors.margins: -Style.spacingXS
			cursorShape: Qt.PointingHandCursor

			onClicked: {
				tagChipRoot.removeClicked()
			}
		}
	}
}
