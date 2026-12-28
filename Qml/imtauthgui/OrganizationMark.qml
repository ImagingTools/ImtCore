// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0

/**
 * OrganizationMark
 *
 * The mark of an organization: its round icon, or its initials when it has none; of the personal space the user symbol.
 * The server cuts the icon to a circle (imtauth::OrganizationIcon), so it is drawn here as it is.
 */
Rectangle {
	id: mark

	property string tenantId: ""
	property string name: ""
	// A round PNG image as base64, empty without an icon
	property string icon: ""
	property bool personal: false
	property int fontSize: Style.fontSizeM

	readonly property bool hasIcon: !mark.personal && mark.icon !== ""
	readonly property int colorIndex: mark.organizationColorIndex(mark.tenantId)
	readonly property var foregrounds: ["#155bb1", "#7441a6", "#905012", "#266478", "#ad4070"]
	readonly property var backgrounds: ["#e6effe", "#f1eafd", "#fff0d9", "#e4f1f6", "#fce9f2"]

	// A rename or a different sort order must not change the mark.
	function organizationColorIndex(tenantId){
		let index = 0
		for (let i = 0; i < tenantId.length; i++)
			index = (index * 31 + tenantId.charCodeAt(i)) % mark.foregrounds.length

		return index
	}

	height: mark.width
	radius: mark.personal || mark.hasIcon ? mark.width / 2 : Style.marginM
	color: mark.hasIcon ? "transparent" : mark.personal ? "#e2f5ef" : mark.backgrounds[mark.colorIndex]

	Image {
		anchors.centerIn: parent
		width: Style.iconSizeM
		height: width
		visible: mark.personal
		source: mark.personal ? "qrc:/" + Style.getIconPath("Icons/User", Icon.State.On, Icon.Mode.Normal) : ""
	}

	Text {
		anchors.centerIn: parent
		visible: !mark.personal && !mark.hasIcon
		text: Functions.initialsOf(mark.name)
		textFormat: Text.PlainText
		color: mark.foregrounds[mark.colorIndex]
		font.family: Style.fontFamilyBold
		font.bold: true
		font.pixelSize: mark.fontSize
	}

	Image {
		objectName: "OrganizationIcon"

		anchors.fill: parent
		visible: mark.hasIcon
		// Drawn smaller than it is stored
		smooth: true
		mipmap: true
		source: mark.hasIcon ? "data:image/png;base64," + mark.icon : ""
	}
}
