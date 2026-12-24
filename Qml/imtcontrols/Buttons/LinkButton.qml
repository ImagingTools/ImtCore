// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0

/*!
	\qmltype LinkButton
	\inqmlmodule imtcontrols
	\brief A button that looks like a link in a text, e.g. "+ Add assignee" or "Reply".

	Use it instead of a Text with a MouseArea: it can be reached with Tab, shows the focus and works with Enter and Space.
	A disabled link is shown as plain text.
*/
Button {
	id: linkButton

	property color linkColor: Style.linkColor
	//! A longer text is cut with "..."; 0 - the width is not limited
	property real maximumWidth: 0

	widthFromDecorator: true
	heightFromDecorator: true

	decorator: Component {
		DecoratorBase {
			id: linkDecorator

			width: linkText.width
			height: linkText.height

			FocusRing {
				anchors.margins: -Style.spacingXS
				active: linkButton.activeFocus
			}

			Text {
				id: linkText

				width: linkButton.maximumWidth > 0 ? Math.min(implicitWidth, linkButton.maximumWidth) : implicitWidth
				elide: Text.ElideRight
				text: linkButton.text
				textFormat: Text.PlainText
				font.family: linkButton.font.family
				font.pixelSize: linkButton.font.pixelSize
				font.bold: linkButton.font.bold
				font.underline: linkButton.hovered
				color: linkButton.enabled ? linkButton.linkColor : Style.textColor
			}
		}
	}
}
