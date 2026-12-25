import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0

ElementView {
    id: elementView;
    property string text;
    property Button button;
    property bool buttonEnabled: true;
	// "default" | "primary" | "danger", see ButtonDecorator
	property string variant: "default"
	// Names the button for the tests; empty, the button names itself after its text
	property string buttonObjectName: ""
    signal clicked();

    controlComp: Component {
        Button {
            id: buttonControl;
			width: Style.sizeHintBXS;
			height: Style.controlHeightM;
            objectName: elementView.buttonObjectName !== "" ? elementView.buttonObjectName : elementView.text.replace(/\s/g, '') + "Button"
            text: elementView.text;
            variant: elementView.variant
            enabled: elementView.buttonEnabled;
            Component.onCompleted: {
                elementView.button = buttonControl
            }
            onClicked: {
                elementView.clicked();
            }
        }
    }
}


