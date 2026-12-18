// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0

/**
 * WorkspaceSwitcher
 *
 * The space the user works in, at the top of the navigation rail: its mark, its name and the role of the user in it.
 * A click drops the list of the spaces under it: the settings of the current one, the invitations, the personal space
 * and the organizations with a search, and the creation of an organization. The list and the switch are the ones of
 * the UserPanel given, which then keeps the account alone in its menu.
 * Folded with the rail, the switcher is the mark alone; its name comes as the hint of the rail.
 */
Item {
	id: switcher;

	objectName: "WorkspaceSwitcher";

	height: Style.controlHeightL;

	// The panel of the account that reads the organizations and switches between them
	property Item userPanel: null;
	property bool collapsed: false;
	property Item menuPanelRef: null;

	readonly property bool personal: switcher.userPanel ? switcher.userPanel.personalSpace : true;
	readonly property string spaceName: switcher.userPanel ? switcher.userPanel.currentSpaceName : "";
	readonly property string spaceRole: switcher.userPanel ? switcher.userPanel.currentSpaceRole : "";
	readonly property bool open: switcher.userPanel ? switcher.userPanel.spacesOpen : false;

	function openSpaces(){
		if (switcher.userPanel){
			if (switcher.menuPanelRef){
				switcher.menuPanelRef.hideHint();
			}
			switcher.userPanel.openSpaces(switcher, null);
		}
	}

	Rectangle {
		id: marker;

		anchors.left: parent.left;
		anchors.leftMargin: Style.marginS;
		anchors.top: parent.top;
		anchors.bottom: parent.bottom;

		width: (switcher.menuPanelRef ? switcher.menuPanelRef.width : switcher.width) - 2 * Style.marginS;

		radius: Style.marginS;
		color: switcherArea.containsMouse || switcher.open ? Style.menuPanelItemHoverColor : "transparent";
	}

	// A person is round, an organization square
	Rectangle {
		id: spaceAvatar;

		anchors.left: parent.left;
		anchors.leftMargin: Style.marginL - (width - Style.menuPanelIconSize) / 2;
		anchors.verticalCenter: parent.verticalCenter;

		width: Style.iconSizeL - Style.marginXXS;
		height: width;
		radius: switcher.personal ? width / 2 : Style.radiusM;
		color: Style.imagingToolsAccentColor;

		Text {
			anchors.centerIn: parent;

			text: Functions.initialsOf(switcher.personal ? AuthorizationController.userTokenProvider.login : switcher.spaceName);
			color: Style.baseColor;
			font.family: Style.fontFamilyBold;
			font.pixelSize: Style.fontSizeS;
			font.bold: true;
		}
	}

	// Something waits for an answer of the user in a space: on the mark, so it shows folded too
	Rectangle {
		id: waitingDot;
		objectName: "WorkspaceSwitcherDot";

		anchors.top: spaceAvatar.top;
		anchors.right: spaceAvatar.right;
		// Centered on the corner, clear of the initials
		anchors.topMargin: -height / 2;
		anchors.rightMargin: -width / 2;

		width: Style.spacingM + 2 * border.width;
		height: width;
		radius: width / 2;

		visible: switcher.userPanel !== null && switcher.userPanel.somethingWaits;
		color: Style.imagingToolsAccentColor;
		border.width: Style.marginXXS;
		border.color: Style.baseColor;
		z: spaceAvatar.z + 1;
	}

	Column {
		id: spaceText;

		anchors.left: spaceAvatar.right;
		anchors.leftMargin: Style.marginM - (spaceAvatar.width - Style.menuPanelIconSize) / 2;
		anchors.right: openIcon.left;
		anchors.rightMargin: Style.marginXS;
		anchors.verticalCenter: parent.verticalCenter;

		visible: !switcher.collapsed;

		Text {
			width: parent.width;

			text: switcher.spaceName;
			textFormat: Text.PlainText;
			color: Style.titleColor;
			font.family: Style.fontFamilyBold;
			font.pixelSize: Style.fontSizeM;
			elide: Text.ElideRight;
		}

		Text {
			width: parent.width;

			visible: text !== "";

			text: switcher.spaceRole;
			textFormat: Text.PlainText;
			color: Style.inactiveTextColor;
			font.family: Style.fontFamily;
			font.pixelSize: Style.fontSizeS;
			elide: Text.ElideRight;
		}
	}

	Image {
		id: openIcon;

		anchors.right: marker.right;
		anchors.rightMargin: Style.marginM;
		anchors.verticalCenter: parent.verticalCenter;

		width: Style.iconSizeS;
		height: width;
		sourceSize.width: width;
		sourceSize.height: height;

		visible: !switcher.collapsed;
		source: "qrc:/" + Style.getIconPath("Icons/Down", Icon.State.On, Icon.Mode.Normal);
		opacity: switcherArea.containsMouse || switcher.open ? 1.0 : Style.opacityHigh;
	}

	MouseArea {
		id: switcherArea;
		objectName: "WorkspaceSwitcherButton";

		anchors.fill: marker;

		hoverEnabled: true;
		cursorShape: containsMouse ? Qt.PointingHandCursor : Qt.ArrowCursor;

		onClicked: {
			switcher.openSpaces();
		}

		onContainsMouseChanged: {
			if (!switcher.menuPanelRef){
				return;
			}

			if (switcher.collapsed && switcherArea.containsMouse){
				switcher.menuPanelRef.showHint(switcher.spaceName, switcher.mapToItem(switcher.menuPanelRef, 0, switcher.height / 2).y);
			}
			else {
				switcher.menuPanelRef.hideHint();
			}
		}
	}
}
