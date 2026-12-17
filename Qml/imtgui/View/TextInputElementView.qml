import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0

ElementView {
	id: root;
	// A checked field keeps the row of its error, so the form does not move when the error appears
	bottomComp: showErrorWhenInvalid ? errorComp : undefined;
	
	property string text;
	property bool textInputFocus: false;
	property var textInputMask;
	property var textInputValidator;
	property bool readOnly: false;
	property bool acceptableInput: true;
	property int maximumLength: -1;
	property string placeHolderText;
	property string borderColor;
	property int echoMode: TextInput.Normal;
	
	property string errorText: qsTr("Enter the correct value");
	property bool showErrorWhenInvalid: false;
	// Holds the error back until the field is edited or revealError() is called (on a save), so an untouched form is not all red.
	property bool deferErrorUntilEdited: false;
	property bool errorRevealed: false;
	readonly property bool errorShown: showErrorWhenInvalid && !acceptableInput && (!deferErrorUntilEdited || errorRevealed);

	function revealError(){
		root.errorRevealed = true;
	}

	onTextEdited: {
		root.errorRevealed = true;
	}

	property int textSize: Style.fontSizeM;
	property int placeHolderTextSize: textSize;
	
	signal accepted();
	signal cancelled();
	signal textEdited();
	signal editingFinished();
	
	onTextInputValidatorChanged: {
		if (textInputValidator && controlItem){
			controlItem.textInputValidator = textInputValidator;
		}
	}
	
	onMaximumLengthChanged: {
		if (controlItem){
			controlItem.maximumLength = maximumLength;
		}
	}
	
	onTextChanged: {
		if (controlItem){
			controlItem.text = text;
		}
	}
	
	onEchoModeChanged: {
		if (controlItem){
			controlItem.echoMode = echoMode;
		}
	}
	
	onBorderColorChanged: {
		if (controlItem){
			controlItem.borderColor = borderColor;
		}
	}
	
	onControlItemChanged: {
		if (controlItem){
			if (textInputValidator){
				controlItem.textInputValidator = textInputValidator;
			}
			
			if (maximumLength >= 0){
				controlItem.maximumLength = maximumLength;
			}
		}
	}
	
	onReadOnlyChanged: {
		if (controlItem){
			controlItem.readOnly = readOnly;
		}
	}
	
	controlComp: textInputComp;

	function ensureVisible(pos){
		if (controlItem){
			controlItem.ensureVisible(pos)
		}
	}

	Component {
		id: textInputComp;
		CustomTextField {
			width: root.fittedControlWidth;
			height: root.controlHeight;
			objectName: "TextField"
			
			text: root.text;
			
			// textInputFocus: root.textInputFocus;
			readOnly: root.readOnly
			placeHolderText: root.placeHolderText;
			echoMode: root.echoMode;
			textInputValidator: root.textInputValidator ? root.textInputValidator : null;
			textSize: root.textSize
			placeHolderTextSize: root.placeHolderTextSize
			
			onAccepted: {
				root.accepted();
			}
			
			onEditingFinished: {
				root.editingFinished();
			}
			
			onCancelled: {
				root.cancelled();
			}
			
			onTextEdited: {
				root.textEdited();
			}
			
			onTextChanged: {
				if(root.text !== text){
					root.text = text
				}
			}
			
			onAcceptableInputChanged: {
				root.acceptableInput = acceptableInput;
			}
		}
	}
	
	Component {
		id: errorComp;
		
		Text {
			objectName: "FieldErrorText";
			text: root.errorText;
			// Hidden, not removed: its row stays
			opacity: root.errorShown ? 1 : 0;
			color: Style.errorTextColor;
			font.family: Style.fontFamily;
			font.pixelSize: Style.fontSizeM;
		}
	}
}

