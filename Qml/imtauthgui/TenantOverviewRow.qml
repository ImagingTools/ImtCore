// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtauthgui 1.0

/**
 * TenantOverviewRow
 *
 * A row of the overview of an organization: the kind of what waits, what it is, and its answers. The main answer is the
 * primary button, a second answer the default one, and Open leads to the section where the rest is. A button with no
 * text is not shown. busy disables the answers while one is sent.
 */
Item {
	id: overviewRow

	property string kind: ""
	property string title: ""
	property string description: ""
	property color badgeColor: Style.baseColor
	property color badgeTextColor: Style.textColor
	property string primaryText: ""
	property string secondaryText: ""
	property string openText: qsTr("Open")
	property bool busy: false

	signal primaryClicked()
	signal secondaryClicked()
	signal openClicked()

	height: visible ? Math.max(textColumn.height, buttonsRow.height) + 2 * Style.marginL : 0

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
		anchors.right: buttonsRow.left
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
			visible: overviewRow.description !== ""
			wrapMode: Text.WordWrap
			text: overviewRow.description
			font.pixelSize: Style.fontSizeS
			color: Style.inactiveTextColor
		}
	}

	Row {
		id: buttonsRow

		anchors.right: parent.right
		anchors.rightMargin: Style.marginL
		anchors.verticalCenter: parent.verticalCenter
		spacing: Style.marginS

		Button {
			objectName: "OverviewPrimaryButton"
			visible: overviewRow.primaryText !== ""
			enabled: !overviewRow.busy
			variant: "primary"
			text: overviewRow.primaryText
			onClicked: overviewRow.primaryClicked()
		}

		Button {
			objectName: "OverviewSecondaryButton"
			visible: overviewRow.secondaryText !== ""
			enabled: !overviewRow.busy
			text: overviewRow.secondaryText
			onClicked: overviewRow.secondaryClicked()
		}

		Button {
			objectName: "OverviewOpenButton"
			visible: overviewRow.openText !== ""
			text: overviewRow.openText
			onClicked: overviewRow.openClicked()
		}
	}

	Rectangle {
		anchors.left: parent.left
		anchors.right: parent.right
		anchors.bottom: parent.bottom
		height: 1
		color: Style.borderColor
	}
}
