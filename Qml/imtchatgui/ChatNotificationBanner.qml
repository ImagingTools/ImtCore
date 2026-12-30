// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.15
import Acf 1.0
import com.imtcore.imtqml 1.0

Rectangle {
	id: chatNotificationBannerRoot
	objectName: "ChatNotificationBanner"
	visible: false
	height: visible ? Style.buttonHeightS : 0
	color: Style.imagingToolsAccentColor
	radius: Style.radiusS

	property string senderName: ""
	property string messagePreview: ""
	property string conversationId: ""

	signal bannerTapped(string conversationId)

	Row {
		id: bannerContent
		anchors.left: parent.left
		anchors.right: parent.right
		anchors.verticalCenter: parent.verticalCenter
		anchors.leftMargin: Style.paddingM
		anchors.rightMargin: Style.paddingS
		spacing: Style.paddingS

		// Avatar
		Rectangle {
			width: Style.controlHeightL
			height: Style.controlHeightL
			radius: width / 2
			color: Style.highlightedTextColor
			opacity: 0.3
			anchors.verticalCenter: parent.verticalCenter

			Text {
				anchors.centerIn: parent
				textFormat: Text.PlainText
				text: chatNotificationBannerRoot.senderName.charAt(0).toUpperCase()
				font.pixelSize: Style.fontSizeXS
				color: Style.highlightedTextColor
				font.bold: true
			}
		}

		Column {
			anchors.verticalCenter: parent.verticalCenter
			width: parent.width - Style.controlHeightL - Style.paddingS - dismissBtn.width - Style.paddingS

			Text {
				textFormat: Text.PlainText
				text: chatNotificationBannerRoot.senderName
				font.pixelSize: Style.fontSizeXS
				font.bold: true
				color: Style.highlightedTextColor
			}

			Text {
				textFormat: Text.PlainText
				text: chatNotificationBannerRoot.messagePreview
				font.pixelSize: Style.fontSizeXS
				color: Style.highlightedTextColor
				opacity: 0.85
				elide: Text.ElideRight
				width: parent.width
			}
		}

		Text {
			id: dismissBtn
			text: "×"
			font.pixelSize: Style.fontSizeM
			color: Style.highlightedTextColor
			opacity: 0.75
			anchors.verticalCenter: parent.verticalCenter

			MouseArea {
				anchors.fill: parent
				onClicked: {
					chatNotificationBannerRoot.dismiss()
				}
			}
		}
	}

	MouseArea {
		anchors.fill: parent
		onClicked: {
			chatNotificationBannerRoot.bannerTapped(chatNotificationBannerRoot.conversationId);
			chatNotificationBannerRoot.dismiss();
		}
	}

	Timer {
		id: autoDismissTimer
		interval: 4000
		onTriggered: {
			chatNotificationBannerRoot.dismiss()
		}
	}

	function show(sender, preview, convId) {
		senderName = sender || "";
		messagePreview = preview || "";
		conversationId = convId || "";
		visible = true;
		autoDismissTimer.restart();
	}

	function dismiss() {
		visible = false;
	}
}
