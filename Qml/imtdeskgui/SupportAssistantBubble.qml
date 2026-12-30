// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.15
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0

/**
 * One message of the SupportAssistant conversation, laid out as in the
 * assistant chats of GitHub: the assistant's words are plain text next to its
 * mark, the user's own message is a light bubble on the right.
 */
Item {
	id: root

	property string text: ""
	property bool assistant: true

	readonly property int avatarSize: Style.controlHeightS
	readonly property int maxBubbleWidth: Math.round(root.width * 0.85)

	height: root.assistant ? Math.max(avatar.height, assistantText.height) : bubble.height

	// -------- assistant

	Rectangle {
		id: avatar
		visible: root.assistant
		width: root.avatarSize
		height: root.avatarSize
		radius: width / 2
		color: Style.imagingToolsAccentColor

		SupportAssistantGlyph {
			anchors.centerIn: parent
			anchors.verticalCenterOffset: 1
			width: Style.iconSizeS
			height: Style.iconSizeS
			color: Style.highlightedTextColor
			dotColor: Style.imagingToolsAccentColor
		}
	}

	Text {
		id: assistantText
		visible: root.assistant
		anchors.left: avatar.right
		anchors.leftMargin: Style.marginM
		anchors.right: parent.right
		y: Math.max(0, (root.avatarSize - Style.fontSizeM * 1.4) / 2)
		text: root.text
		font.pixelSize: Style.fontSizeM
		font.family: Style.fontFamily
		color: Style.textColor
		wrapMode: Text.Wrap
		lineHeight: 1.2
		textFormat: Text.PlainText
	}

	// -------- user

	Rectangle {
		id: bubble
		visible: !root.assistant
		anchors.right: parent.right
		width: Math.min(root.maxBubbleWidth, userText.implicitWidth + 2 * Style.marginL)
		height: userText.height + 2 * Style.marginM
		radius: Style.radiusL
		color: Style.backgroundColor
		border.width: 1
		border.color: Style.borderColor

		Text {
			id: userText
			x: Style.marginL
			y: Style.marginM
			width: Math.min(root.maxBubbleWidth - 2 * Style.marginL, implicitWidth)
			text: root.text
			font.pixelSize: Style.fontSizeM
			font.family: Style.fontFamily
			color: Style.textColor
			wrapMode: Text.Wrap
			lineHeight: 1.2
			textFormat: Text.PlainText
		}
	}
}
