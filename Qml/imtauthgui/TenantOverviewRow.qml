// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtauthgui 1.0

/**
 * TenantOverviewRow
 *
 * A row of the overview of an organization: the kind of what waits, what it is, and the button to the section that answers it.
 */
Item {
	id: overviewRow

	property string kind: ""
	property string title: ""
	property string description: ""
	property color badgeColor: Style.baseColor
	property color badgeTextColor: Style.textColor

	signal openClicked()

	height: visible ? Math.max(textColumn.height, openButton.height) + 2 * Style.marginL : 0

	StatusBadge {
		id: kindBadge

		anchors.left: parent.left
		anchors.leftMargin: Style.marginL
		anchors.verticalCenter: parent.verticalCenter
		width: Style.sizeHintBXS
		text: overviewRow.kind
		badgeColor: overviewRow.badgeColor
		badgeBorderColor: overviewRow.badgeColor
		textColor: overviewRow.badgeTextColor
	}

	Column {
		id: textColumn

		anchors.left: kindBadge.right
		anchors.leftMargin: Style.marginL
		anchors.right: openButton.left
		anchors.rightMargin: Style.marginL
		anchors.verticalCenter: parent.verticalCenter
		spacing: Style.marginXXS

		BaseText {
			id: titleText

			objectName: "OverviewRowTitle"
			width: parent.width
			wrapMode: Text.WordWrap
			text: overviewRow.title
			font.bold: true
		}

		BaseText {
			width: parent.width
			wrapMode: Text.WordWrap
			text: overviewRow.description
			font.pixelSize: Style.fontSizeS
			color: Style.inactiveTextColor
		}
	}

	Button {
		id: openButton

		objectName: "OverviewOpenButton"
		anchors.right: parent.right
		anchors.rightMargin: Style.marginL
		anchors.verticalCenter: parent.verticalCenter
		text: qsTr("Open")
		onClicked: overviewRow.openClicked()
	}

	Rectangle {
		anchors.left: parent.left
		anchors.right: parent.right
		anchors.bottom: parent.bottom
		height: 1
		color: Style.borderColor
	}
}
