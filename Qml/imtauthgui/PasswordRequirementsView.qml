// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0

Column {
	id: checklist;

	property var policy: null;
	property string login: "";
	property string password: "";

	readonly property var violatedRules: checklist.policy && checklist.policy.loaded && checklist.password !== ""
			? checklist.policy.validate(checklist.login, checklist.password) : [];
	readonly property var ruleIds: checklist.policy
			? checklist.policy.visibleRequirementIds(checklist.violatedRules) : [];
	readonly property bool hasRequirements: checklist.ruleIds.length > 0;

	spacing: Style.marginXS;
	visible: checklist.hasRequirements;

	Text {
		width: parent.width;
		text: qsTr("Password requirements:");
		wrapMode: Text.WordWrap;
		color: Style.textColor;
		font.family: Style.fontFamily;
		font.pixelSize: Style.fontSizeM;
		font.bold: true;
	}

	Repeater {
		model: checklist.ruleIds;

		Row {
			id: ruleRow;
			width: checklist.width;
			spacing: Style.marginS;

			readonly property bool entered: checklist.password !== "";
			readonly property bool failed: ruleRow.entered && checklist.violatedRules.indexOf(modelData) >= 0;
			readonly property color statusColor: !ruleRow.entered ? Style.subtitleColor
					: ruleRow.failed ? Style.errorTextColor : Style.successColor;

			Text {
				id: statusIcon;
				width: Style.fontSizeL;
				text: !ruleRow.entered ? "\u2022" : ruleRow.failed ? "\u00d7" : "\u2713";
				horizontalAlignment: Text.AlignHCenter;
				color: ruleRow.statusColor;
				font.family: Style.fontFamily;
				font.pixelSize: Style.fontSizeM;
				font.bold: ruleRow.entered;
			}

			Text {
				width: Math.max(0, ruleRow.width - statusIcon.width - ruleRow.spacing);
				text: checklist.policy ? checklist.policy.describeRule(modelData) : "";
				wrapMode: Text.WordWrap;
				color: ruleRow.statusColor;
				font.family: Style.fontFamily;
				font.pixelSize: Style.fontSizeM;
			}
		}
	}
}
