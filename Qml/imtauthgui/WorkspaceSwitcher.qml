// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0

Item {
	id: switcher;

	objectName: "WorkspaceSwitcher";

	height: Style.controlHeightL + Style.marginL;

	// The panel of the account that reads the organizations and switches between them
	property Item userPanel: null;
	property bool collapsed: false;
	property Item menuPanelRef: null;

	readonly property bool switching: AuthorizationController.tenantSwitchInProgress;
	readonly property string spaceName: switcher.userPanel ? switcher.userPanel.currentSpaceName : "";
	readonly property string spaceRole: switcher.userPanel ? switcher.userPanel.currentSpaceRole : "";
	readonly property string spaceIcon: switcher.userPanel ? switcher.userPanel.currentSpaceIcon : "";
	readonly property bool open: switcher.userPanel ? switcher.userPanel.spacesOpen : false;

	function openSpaces(){
		if (switcher.userPanel && !switcher.switching){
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

		radius: Style.marginM;
		color: switcherArea.containsMouse ? Style.menuPanelItemHoverColor : Style.baseColor;
		border.width: switcher.collapsed ? 0 : 1;
		border.color: switcher.open ? Style.imagingToolsAccentColor : Style.borderColor;

		WorkspaceRow {
			anchors.fill: parent;
			tenantId: AuthorizationController.currentTenantId;
			name: switcher.spaceName;
			icon: switcher.spaceIcon;
			detail: switcher.switching ? qsTr("Switching…") : switcher.spaceRole;
			expandable: true;
			expanded: switcher.open;
			collapsed: switcher.collapsed;
			pendingCount: switcher.userPanel ? switcher.userPanel.personalPendingCount + AuthorizationController.pendingInvitationsCount : 0;
			opacity: switcher.switching ? Style.opacityHigh : 1;
		}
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
