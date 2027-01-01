// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0

// An entry of the MenuPanelTabBar: the icon over the name
DecoratorBase {
	id: tabDecorator;

	width: Style.buttonWidthXL;
	height: Style.menuPanelTabsHeight;

	readonly property bool isSelected: !tabDecorator.baseElement ? false : tabDecorator.baseElement.selected;
	// Not the hover: after a tap on a touch screen it would stay until the next one
	readonly property bool isPressed: !tabDecorator.baseElement ? false : tabDecorator.baseElement.mouseArea.pressed;
	readonly property string badge: !tabDecorator.baseElement ? "" : tabDecorator.baseElement.badge;

	Column {
		id: content;

		anchors.centerIn: parent;

		width: parent.width;
		spacing: Style.marginXXXS;

		Rectangle {
			id: marker;

			anchors.horizontalCenter: parent.horizontalCenter;

			width: Math.min(parent.width - 2 * Style.marginXXS, Style.iconSizeM + 2 * Style.marginL);
			height: Style.iconSizeM + Style.marginS;
			radius: height / 2;
			color: tabDecorator.isSelected ? Style.menuPanelItemSelectedColor
				: tabDecorator.isPressed ? Style.menuPanelItemHoverColor : "transparent";

			Image {
				id: image;

				anchors.centerIn: parent;

				width: Style.iconSizeM;
				height: width;
				fillMode: Image.PreserveAspectFit;
				sourceSize.width: width;
				sourceSize.height: height;
				source: tabDecorator.baseElement && tabDecorator.baseElement.iconSource ? tabDecorator.baseElement.iconSource : "";
			}

			Rectangle {
				id: badgeRect;

				anchors.left: image.right;
				anchors.leftMargin: -Style.marginS;
				anchors.top: parent.top;
				anchors.topMargin: -Style.marginXXXS;

				height: Style.fontSizeXS + Style.marginXXS;
				width: Math.max(height, badgeText.width + Style.marginS);
				radius: height / 2;
				visible: tabDecorator.badge !== "";
				color: Style.imagingToolsAccentColor;

				Text {
					id: badgeText;

					anchors.centerIn: parent;

					text: tabDecorator.badge;
					color: Style.highlightedTextColor;
					font.family: Style.fontFamilyBold;
					font.pixelSize: Style.fontSizeXXS;
				}
			}
		}

		Text {
			id: description;

			width: parent.width;
			leftPadding: Style.marginXXXS;
			rightPadding: Style.marginXXXS;

			horizontalAlignment: Text.AlignHCenter;
			elide: Text.ElideRight;
			maximumLineCount: 1;

			text: !tabDecorator.baseElement ? "" : tabDecorator.baseElement.text;
			// As in the rail, the open page carries the weight: the tint alone does not say where the user is
			color: tabDecorator.isSelected ? Style.titleColor : Style.textColor;
			font.family: tabDecorator.isSelected ? Style.fontFamilyBold : Style.fontFamily;
			font.pixelSize: Style.fontSizeXS;
		}
	}
}
