// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0

// Shared by the rail, the space menu and the sign-in chooser.
Item {
	id: workspaceRow

	height: Style.controlHeightL + Style.marginL

	property string tenantId: ""
	property string name: ""
	property string detail: ""
	property bool selected: false
	property bool highlighted: false
	property bool collapsed: false
	property bool expandable: false
	property bool expanded: false
	property int pendingCount: 0

	readonly property bool personal: workspaceRow.tenantId === ""
	readonly property int colorIndex: workspaceRow.organizationColorIndex(workspaceRow.tenantId)
	readonly property var foregrounds: [Style.linkColor, Style.doneColor, Style.attentionColor, Style.successColor, Style.textColor]
	readonly property var backgrounds: [Style.popupInfoBackgroundColor, Style.doneSubtleColor, Style.attentionSubtleColor, Style.successSubtleColor, Style.neutralSubtleColor]

	// A rename or a different sort order must not change the mark.
	function organizationColorIndex(tenantId){
		let index = 0
		for (let i = 0; i < tenantId.length; i++)
			index = (index * 31 + tenantId.charCodeAt(i)) % workspaceRow.foregrounds.length

		return index
	}

	Rectangle {
		anchors.fill: parent
		anchors.leftMargin: Style.marginXS
		anchors.rightMargin: Style.marginXS
		radius: Style.marginM
		color: workspaceRow.selected ? Style.imagingToolsAccentColor : "transparent"
		opacity: 0.09
	}

	Rectangle {
		anchors.fill: parent
		anchors.leftMargin: Style.marginXS
		anchors.rightMargin: Style.marginXS
		radius: Style.marginM
		color: workspaceRow.highlighted ? Style.menuPanelItemHoverColor : "transparent"
	}

	Rectangle {
		id: mark

		// Centered by the margin: switching between the left and the horizontalCenter anchors
		// has both of them set for a moment, which stretches the mark to the width of the row.
		readonly property real expandedMargin: workspaceRow.expandable ? Style.marginS : Style.marginL

		anchors.left: parent.left
		anchors.leftMargin: workspaceRow.collapsed ? (workspaceRow.width - mark.width) / 2 : mark.expandedMargin
		anchors.verticalCenter: parent.verticalCenter

		width: workspaceRow.expandable ? Style.iconSizeL : Style.iconSizeL + Style.marginXXS
		height: mark.width
		radius: workspaceRow.personal ? mark.width / 2 : Style.marginM
		color: workspaceRow.personal ? Style.successSubtleColor : workspaceRow.backgrounds[workspaceRow.colorIndex]

		Image {
			anchors.centerIn: parent
			width: Style.iconSizeM
			height: width
			visible: workspaceRow.personal
			source: workspaceRow.personal ? "qrc:/" + Style.getIconPath("Icons/User", Icon.State.On, Icon.Mode.Normal) : ""
		}

		Text {
			anchors.centerIn: parent
			visible: !workspaceRow.personal
			text: Functions.initialsOf(workspaceRow.name)
			textFormat: Text.PlainText
			color: workspaceRow.foregrounds[workspaceRow.colorIndex]
			font.family: Style.fontFamilyBold
			font.bold: true
			font.pixelSize: Style.fontSizeM
		}
	}

	Column {
		id: labels

		anchors.left: mark.right
		anchors.leftMargin: Style.marginS
		anchors.right: indicator.visible ? indicator.left : parent.right
		anchors.rightMargin: Style.marginS
		anchors.verticalCenter: parent.verticalCenter
		visible: !workspaceRow.collapsed

		Text {
			width: labels.width
			text: workspaceRow.name
			textFormat: Text.PlainText
			color: workspaceRow.selected ? Style.imagingToolsAccentColor : Style.titleColor
			font.family: Style.fontFamilyBold
			font.bold: true
			font.pixelSize: Style.fontSizeM
			elide: Text.ElideRight
		}

		Text {
			width: labels.width
			visible: workspaceRow.detail !== ""
			text: workspaceRow.detail
			textFormat: Text.PlainText
			color: Style.subtitleColor
			font.family: Style.fontFamily
			font.pixelSize: Style.fontSizeS
			elide: Text.ElideRight
		}
	}

	Image {
		id: indicator

		anchors.right: parent.right
		anchors.rightMargin: workspaceRow.expandable ? Style.marginS : Style.marginL
		anchors.verticalCenter: parent.verticalCenter
		width: Style.iconSizeS
		height: width
		visible: !workspaceRow.collapsed && (workspaceRow.expandable || workspaceRow.selected)
		rotation: workspaceRow.expanded ? 180 : 0
		source: !indicator.visible ? "" : workspaceRow.expandable ? "qrc:/" + Style.getIconPath("Icons/Down", Icon.State.On, Icon.Mode.Normal)
			: "qrc:/" + Style.getIconPath("Icons/Ok", Icon.State.On, Icon.Mode.Selected)
	}

	Rectangle {
		id: badge
		objectName: "WorkspaceSwitcherDot"

		anchors.top: mark.top
		anchors.right: mark.right
		anchors.topMargin: -Style.marginXS
		anchors.rightMargin: -Style.marginXS
		visible: workspaceRow.pendingCount > 0
		height: Style.iconSizeS + Style.marginXXS
		width: Math.max(badge.height, countLabel.contentWidth + Style.marginS)
		radius: badge.height / 2
		color: Style.imagingToolsAccentColor
		border.width: 1
		border.color: Style.baseColor

		Text {
			id: countLabel
			anchors.centerIn: parent
			text: workspaceRow.pendingCount > 99 ? "99+" : workspaceRow.pendingCount
			color: Style.highlightedTextColor
			font.family: Style.fontFamilyBold
			font.pixelSize: Style.fontSizeS
		}
	}
}
