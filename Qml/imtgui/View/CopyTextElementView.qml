// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0

// A read-only text that is taken over elsewhere, e.g. a key, with a button that copies it
ElementView {
	id: root;

	property string text: "";
	property string copyToolTip: qsTr("Copy");
	property bool copied: false;

	onTextChanged: {
		root.copied = false;
	}

	controlComp: Component {
		Item {
			width: root.fittedControlWidth;
			height: root.controlHeight;

			CustomTextField {
				id: textField;
				objectName: "TextField";

				anchors.left: parent.left;
				anchors.right: copyButton.left;
				anchors.rightMargin: Style.marginS;
				height: parent.height;

				readOnly: true;
				text: root.text;
			}

			ToolButton {
				id: copyButton;
				objectName: "CopyTextButton";

				anchors.right: parent.right;
				anchors.verticalCenter: parent.verticalCenter;
				width: parent.height;
				height: width;

				enabled: root.text !== "";
				tooltipText: root.copied ? qsTr("Copied") : root.copyToolTip;
				iconSource: "qrc:/" + Style.getIconPath(root.copied ? "Icons/Ok" : "Icons/Copy", enabled ? Icon.State.On : Icon.State.Off, enabled ? Icon.Mode.Normal : Icon.Mode.Disabled);

				onClicked: {
					textField.selectAll();
					textField.copy();
					root.copied = true;
				}
			}
		}
	}
}
