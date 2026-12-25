// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import imtcontrols 1.0

/**
 * InfoNoteView
 *
 * A framed note in a form or a dialog: what an action does before it is done, a check that failed, a consequence.
 * tone picks the background: "neutral" (the default), "accent", "attention" or "danger".
 */
Rectangle {
	id: infoNote

	property string text: ""
	property string tone: "neutral"
	property int textFormat: Text.PlainText

	height: noteText.height + 2 * Style.marginM
	visible: infoNote.text !== ""
	radius: Style.radiusS
	color: infoNote.backgroundColor(infoNote.tone)
	border.width: 1
	border.color: Style.borderColor

	function backgroundColor(tone) {
		if (tone === "accent")
			return Style.accentSubtleColor
		if (tone === "attention")
			return Style.attentionSubtleColor
		if (tone === "danger")
			return Style.dangerSubtleColor
		return Style.alternateBaseColor
	}

	BaseText {
		id: noteText

		anchors.left: parent.left
		anchors.leftMargin: Style.marginL
		anchors.right: parent.right
		anchors.rightMargin: Style.marginL
		anchors.verticalCenter: parent.verticalCenter

		text: infoNote.text
		textFormat: infoNote.textFormat
		wrapMode: Text.WordWrap
		font.pixelSize: Style.fontSizeS
		color: Style.subtitleColor
	}
}
