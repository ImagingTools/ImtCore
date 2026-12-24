// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0

/*!
	\qmltype FocusRing
	\inqmlmodule imtcontrols
	\brief The frame that shows which element has the keyboard focus. Bind \c active to the activeFocus of the element:
	the frame is shown only while the user moves the focus with the keyboard, not after a click or on an opened page.
*/
Rectangle {
	id: focusRing

	property bool active: false

	visible: focusRing.active && KeyboardFocus.isShown
	anchors.fill: parent
	radius: Style.buttonRadius
	color: "transparent"
	border.width: Style.focusRingWidth
	border.color: Style.focusRingColor
}
