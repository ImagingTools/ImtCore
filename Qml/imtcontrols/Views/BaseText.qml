import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0

Text {
    id: titleLogin;

    color: Style.textColor;
    font.family: Style.fontFamily;
    font.pixelSize: Style.fontSizeM;

    // The names and descriptions of documents are typed by users: markup in them is not interpreted.
    // A text with markup of its own sets the format.
    textFormat: Text.PlainText;

    elide: Text.ElideRight;

    Component{
        id: emptyDecorator;
        Item{
            property Item rootItem: null;
        }
    }

    Loader{
        id: titleDecoratorLoader1;

        sourceComponent: Style.inputTitleDecorator !==undefined ? Style.inputTitleDecorator: emptyDecorator;
        onLoaded: {}
    }
}
