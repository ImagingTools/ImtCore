import QtQuick 2.12
import Qt5Compat.GraphicalEffects 6.0
import QtGraphicalEffects 1.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0

DecoratorBase {
    id: commonButtonDecorator

    height: content.height + Style.marginM;

    clip: true;

    Rectangle {
        id: background

        anchors.fill: parent
        color: !commonButtonDecorator.baseElement ? "transparent" :
                              commonButtonDecorator.baseElement.highlighted ? Style.selectedColor :
                              commonButtonDecorator.baseElement.down || commonButtonDecorator.baseElement.checked ?
                                   Style.buttonPressedColor : commonButtonDecorator.baseElement.selected ?
                                       Style.buttonHoverColor : "transparent";
    }

    Column {
        id: content;

        anchors.verticalCenter: commonButtonDecorator.verticalCenter;
        anchors.left: commonButtonDecorator.left;
        anchors.leftMargin: Style.marginM;
        anchors.right: commonButtonDecorator.right;
        anchors.rightMargin: Style.marginM;

        Text {
            id: textObj

            width: parent.width;

            color: !commonButtonDecorator.baseElement ? "transparent" : commonButtonDecorator.baseElement.enabled ? Style.textColor : Style.inactiveTextColor

            font.pixelSize: Style.fontSizeM
            font.family: Style.fontFamily

            textFormat: Text.PlainText
            text: !commonButtonDecorator.baseElement ? "" : commonButtonDecorator.baseElement.text
            elide: Text.ElideRight;
        }

        Text {
            id: descriptionText

            width: parent.width;

            color: Style.inactiveTextColor

            font.pixelSize: Style.fontSizeS
            font.family: Style.fontFamily

            textFormat: Text.PlainText;
            text: !commonButtonDecorator.baseElement ? "" : commonButtonDecorator.baseElement.description;
            elide: Text.ElideRight;

            visible: text !== "";
        }
    }
}


