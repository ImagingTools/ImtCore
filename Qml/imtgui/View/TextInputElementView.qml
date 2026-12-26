import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0

ElementView {
	id: root;
	// The row of the error takes its place only with the error: a valid field has no empty line under it
	bottomComp: errorShown ? errorComp : undefined;
	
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
	readonly property bool errorHeldBack: deferErrorUntilEdited && !errorRevealed;
	// Why the server refused the entered text; the owner clears it when the text is edited
	property string refusalText: "";
	readonly property bool errorShown: refusalText !== "" || showErrorWhenInvalid && !acceptableInput && !errorHeldBack;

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
			// The field itself shows the border of an error only while it has the focus
			borderColorConst: root.errorShown ? Style.errorTextColor : "";
			borderColor: acceptableInput || root.errorHeldBack ? Style.iconColorOnSelected : Style.errorTextColor;
			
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
			wrapMode: Text.WordWrap;
			text: root.refusalText !== "" ? root.refusalText : root.errorText;
			color: Style.errorTextColor;
			font.family: Style.fontFamily;
			font.pixelSize: Style.fontSizeM;
		}
	}
}

