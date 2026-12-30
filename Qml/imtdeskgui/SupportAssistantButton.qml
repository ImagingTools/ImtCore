// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.15
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0

/**
 * Button of SupportAssistant: the primary one is filled with the accent colour,
 * so on every step there is one button that obviously comes next.
 */
Rectangle {
	id: root

	property string text: ""
	property bool primary: false

	signal clicked()

	width: buttonText.implicitWidth + 2 * Style.marginL
	height: Style.controlHeightM
	radius: Style.radiusM
	activeFocusOnTab: true
	opacity: root.enabled ? (buttonMouse.containsMouse && root.primary ? 0.88 : 1) : 0.5
	color: root.primary ? Style.imagingToolsAccentColor
						: (buttonMouse.containsMouse ? Style.selectedColor : Style.baseColor)
	border.width: root.primary ? 0 : 1
	border.color: Style.borderColor

	Text {
		id: buttonText
		anchors.centerIn: parent
		text: root.text
		font.pixelSize: Style.fontSizeM
		font.family: Style.fontFamilyBold
		font.bold: root.primary
		color: root.primary ? Style.highlightedTextColor : Style.textColor
	}

	MouseArea {
		id: buttonMouse
		anchors.fill: parent
		hoverEnabled: true
		enabled: root.enabled
		cursorShape: Qt.PointingHandCursor
		onClicked: root.clicked()
	}

	// Outside of the button, so it is visible on the accent colour too
	FocusRing {
		anchors.margins: -Style.spacingXXS
		radius: root.radius + Style.spacingXXS
		active: root.activeFocus
	}

	Keys.onPressed: {
		if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space){
			event.accepted = true
			root.clicked()
		}
	}
}
