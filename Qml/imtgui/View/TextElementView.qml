import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0

ElementView {
    id: textElementView;

    controlComp: textComp;

    property string text;

    property Text textRef;

    Component {
        id: textComp;

        Text {
            id: txt;

            // level with the name, which is centred on the height of a control
            height: Style.controlHeightM;
            verticalAlignment: Text.AlignVCenter;

            color: Style.textColor;

            font.family: Style.fontFamily;
            font.pixelSize: Style.fontSizeM;
            textFormat: Text.PlainText;
            text: textElementView.text;

            Component.onCompleted: {
                textElementView.textRef = txt;
            }
        }
    }
}


