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
    // the text is a whole number inside the bounds; value keeps the last such number while it is not
    property bool inputValid: true;
    property bool inputActiveFocus: root.controlItem ? root.controlItem.textInputActiveFocus : false;

    // The focus left a text that is not a valid number; editingFinished does not come then (Qt emits it only for acceptable input)
    signal invalidInputDiscarded();

    onInputActiveFocusChanged: {
        if (!root.inputActiveFocus && !root.inputValid){
            root.invalidInputDiscarded()
        }
    }

    IntValidator {
        id: intValidator;
    }

    Component.onCompleted: {
        root.textInputValidator = intValidator;
    }

    // Not acceptableInput: Qt does not say it is updated before textChanged, and a stale value let "1" through on the way to "14"
    onTextChanged: {
        let number = Number(text)
        inputValid = text !== "" && Number.isInteger(number) && number >= intValidator.bottom && number <= intValidator.top
        if (inputValid){
            value = number
        }
    }

    onValueChanged: {
        text = value.toString();
    }
}


