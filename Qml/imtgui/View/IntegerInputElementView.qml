import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0

TextInputElementView {
    id: root;

    property alias topValue: intValidator.top;
    property alias bottomValue: intValidator.bottom;

    property int value: 0;

    IntValidator {
        id: intValidator;
    }

    Component.onCompleted: {
        root.textInputValidator = intValidator;
    }

    // Not acceptableInput: Qt does not say it is updated before textChanged, and a stale value let "1" through on the way to "14"
    onTextChanged: {
        let number = Number(text)
        if (text !== "" && Number.isInteger(number) && number >= intValidator.bottom && number <= intValidator.top){
            value = number
        }
    }

    onValueChanged: {
        text = value.toString();
    }
}


