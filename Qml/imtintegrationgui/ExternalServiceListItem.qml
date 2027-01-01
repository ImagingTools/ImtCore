// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.15
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0
import imtgui 1.0

/**
	ExternalServiceListItem

	Row of a service in ExternalServicesPage: name, how it is used and whether it is proposed first.
*/
Item {
	id: listItem

	property var service: ({})
	property bool isSelected: false
	readonly property bool isEnabled: listItem.service.isEnabled === true

	signal clicked()

	height: textColumn.height + 2 * Style.marginM

	function stateText(){
		if (!listItem.isEnabled){
			return qsTr("Not used")
		}

		switch (listItem.service.workMode){
		case "direct":
			return listItem.service.model ? qsTr("Connected") + " \u00b7 " + listItem.service.model : qsTr("Connected")
		case "local":
			return qsTr("On the user's computer")
		}

		return qsTr("By hand")
	}

	Rectangle {
		anchors.fill: parent
		radius: Style.radiusM
		color: listItem.isSelected ? Style.menuPanelItemSelectedColor : clickArea.containsMouse ? Style.menuPanelItemHoverColor : "transparent"
	}

	Rectangle {
		id: stateDot

		anchors.left: parent.left
		anchors.leftMargin: Style.marginM
		anchors.verticalCenter: parent.verticalCenter
		width: Style.iconSizeXXXS
		height: width
		radius: width / 2
		color: listItem.isEnabled ? Style.successColor : Style.borderColor2
	}

	Column {
		id: textColumn

		anchors.left: stateDot.right
		anchors.leftMargin: Style.marginM
		anchors.right: defaultMark.visible ? defaultMark.left : parent.right
		anchors.rightMargin: Style.marginM
		anchors.verticalCenter: parent.verticalCenter
		spacing: Style.spacingXXS

		BaseText {
			width: parent.width
			text: listItem.service.name ? listItem.service.name : ""
		}

		BaseText {
			objectName: "ExternalServiceState"
			width: parent.width
			text: listItem.stateText()
			font.pixelSize: Style.fontSizeS
			color: Style.subtitleColor
		}
	}

	Rectangle {
		id: defaultMark

		anchors.right: parent.right
		anchors.rightMargin: Style.marginM
		anchors.verticalCenter: parent.verticalCenter
		visible: listItem.service.isDefault === true
		width: defaultText.width + 2 * Style.marginS
		height: defaultText.height + 2 * Style.spacingXXS
		radius: height / 2
		color: Style.successSubtleColor

		BaseText {
			id: defaultText

			anchors.centerIn: parent
			text: qsTr("First choice")
			font.pixelSize: Style.fontSizeXS
			color: Style.successColor
		}
	}

	ClickArea {
		id: clickArea

		anchors.fill: parent
		radius: Style.radiusM

		onClicked: {
			listItem.clicked()
		}
	}
}


