// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import imtcontrols 1.0

/*!
	\qmltype CollapsibleSectionHeader
	\inqmlmodule imtdeskgui
	\brief Clickable title of a section of the ticket editor that folds its content away.

	Long descriptions and histories push the comments out of sight; folding them brings the comments back.
	The header only reports clicks via toggled(); the owner flips \c expanded and hides its content.
*/
Item {
	id: root

	property string title: ""
	//! Short text after the title, e.g. the number of entries
	property string hint: ""
	property bool expanded: true
	property color textColor: Style.subtitleColor

	signal toggled()

	width: parent ? parent.width : 0
	height: Math.max(Style.iconSizeS, titleText.height) + 4

	Row {
		anchors.verticalCenter: parent.verticalCenter
		spacing: Style.spacingS

		Image {
			anchors.verticalCenter: parent.verticalCenter
			width: Style.iconSizeS
			height: width
			source: "qrc:/" + Style.getIconPath(root.expanded ? "Icons/Down" : "Icons/Right", Icon.State.On, Icon.Mode.Normal)
			sourceSize.width: width
			sourceSize.height: height
		}

		Text {
			id: titleText
			anchors.verticalCenter: parent.verticalCenter
			text: root.title
			font.pixelSize: Style.fontSizeM
			font.bold: true
			color: root.textColor
		}

		Text {
			anchors.verticalCenter: parent.verticalCenter
			visible: root.hint !== ""
			text: root.hint
			font.pixelSize: Style.fontSizeS
			color: Style.inactiveTextColor
		}
	}

	MouseArea {
		anchors.fill: parent
		cursorShape: Qt.PointingHandCursor
		onClicked: root.toggled()
	}
}
