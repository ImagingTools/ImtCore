// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0

/*!
	\qmltype ClickArea
	\inqmlmodule imtcontrols
	\brief A mouse area that can be used from the keyboard too: it is reached with Tab, shows the focus and reports
	Enter and Space as a click.

	Lay it over an element with its own look that acts as a button. For ordinary buttons use Button, ToolButton or LinkButton.
*/
Item {
	id: clickArea

	//! Corner radius of the focus ring, usually the one of the element below
	property real radius: Style.buttonRadius
	readonly property alias containsMouse: mouseArea.containsMouse
	readonly property alias pressed: mouseArea.pressed

	signal clicked()

	activeFocusOnTab: true

	onActiveFocusChanged: {
		if (clickArea.activeFocus){
			Functions.showInView(clickArea, Style.marginM)
		}
	}

	Keys.onPressed: {
		if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space){
			event.accepted = true
			clickArea.clicked()
		}
	}

	FocusRing {
		radius: clickArea.radius
		active: clickArea.activeFocus
	}

	MouseArea {
		id: mouseArea
		objectName: "MouseArea"
		anchors.fill: parent
		hoverEnabled: clickArea.enabled
		cursorShape: clickArea.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
		onClicked: clickArea.clicked()
	}
}
