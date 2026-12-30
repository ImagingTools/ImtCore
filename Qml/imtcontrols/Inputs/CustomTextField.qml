import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0;
import imtcontrols 1.0;

FocusScope {
	id: containerTextField;
	
	height: Style.controlHeightL;
	
	// property alias text: textField.text;
	property string text: textField.text; // for web TEMP!!!
	property alias acceptableInput: textField.acceptableInput;
	property alias textInputFocus: textField.focus;
	property alias textInputActiveFocus: textField.activeFocus;
	property alias textInputMask: textField.inputMask;
	property alias textInputValidator: textField.validator;
	property alias readOnly: textField.readOnly;
	property alias horizontalAlignment: textField.horizontalAlignment;
	property alias borderWidth: mainRect.border.width;
	property alias color: mainRect.color;
	property alias leftPadding: textField.leftPadding;
	
	property alias maximumLength: textField.maximumLength;
	property alias selectionStart: textField.selectionStart;
	property alias selectionEnd: textField.selectionEnd;
	
	property string placeHolderText;
	property string focusColor: Style.textSelectedColor;
	
	property string fontColor: Style.textColor;
	property alias fontFamily: textField.font.family;
	property string placeHolderFontColor: Style.placeHolderTextColor;
	
	property color borderColor: containerTextField.acceptableInput ? Style.iconColorOnSelected : Style.errorTextColor;
	
	property string borderColorConst: "";
	
	property int radius: Style.textFieldRadius;
	property int textSize: Style.fontSizeM;
	property int placeHolderTextSize: textSize;
	property int echoMode: TextInput.Normal;
	property int margin: Style.marginM;
	
	property int textFieldLeftMargin: margin;
	property int textFieldRightMargin: margin;
	
	property bool fontBold: false;
	property bool hasActionMenu: true;
	property bool autoEditingFinished: true;
	property int editingFinishedTimerInterval: 700;
	
	property real placeHolderOpacity: 1;

	// A password field gets a button that shows what was typed; off where a view draws its own.
	property bool passwordRevealEnabled: true;
	// Stays true once the field has been a password field, so revealing it keeps the button.
	property bool isPasswordField: false;
	readonly property bool passwordRevealVisible: containerTextField.passwordRevealEnabled && containerTextField.isPasswordField && !containerTextField.readOnly;

	Component.onCompleted: {
		if (containerTextField.echoMode === TextInput.Password){
			containerTextField.isPasswordField = true;
		}
	}

	onEchoModeChanged: {
		if (containerTextField.echoMode === TextInput.Password){
			containerTextField.isPasswordField = true;
		}
	}
	
	signal accepted();
	signal cancelled();
	signal textEdited();
	signal editingFinished();
	
	Keys.onPressed: {
		if (containerTextField.activeFocus){
			if (event.key === Qt.Key_Escape){
				containerTextField.cancelled();
			}
			else if (event.key === Qt.Key_Delete && textField.selectedText !== ""){
				textField.remove(textField.selectionStart, textField.selectionEnd);

				containerTextField.editingFinished();
			}
		}
	}

	onTextChanged: {
		textField.text = text;// for web TEMP!!!
	}
	
	// Gives what was typed at once, without waiting for the pause after typing (event "CommitInput")
	function commitInput(){
		if (editingFinishedTimer.running && containerTextField.autoEditingFinished){
			editingFinishedTimer.stop();
			containerTextField.editingFinished();
		}
	}

	Component.onDestruction: {
		Events.unSubscribeEvent("CommitInput", containerTextField.commitInput);
	}

	function select(from, to){
		textField.select(from, to)
	}
	
	function selectAll(){
		textField.selectAll()
	}

	function setFocus(value){
		textField.focus = value;
	}

	// Gives the keyboard to the input itself, as a click does
	function forceInputFocus(){
		textField.forceActiveFocus();
	}
	
	function ensureVisible(pos){
		textField.ensureVisible(pos);
	}

	function copy(){
		textField.copy()
	}
	
	onActiveFocusChanged: {
		if (containerTextField.activeFocus){
			Functions.showInView(containerTextField, Style.marginM);
		}
	}
	
	onFocusChanged: {
		if (containerTextField.focus){
			if (!containerTextField.readOnly){
				textField.selectAll();
			}
			
			textField.focus = true;
			textField.forceActiveFocus();
		}
		else {
			textField.focus = false;
		}
	}
	
	Rectangle {
		id: mainRect;
		
		anchors.fill: parent;
		
		color: containerTextField.readOnly ? Style.alternateBaseColor : Style.inputBackgroundColor;

		radius: containerTextField.radius;

		border.color: containerTextField.borderColorConst !== "" ?
						  containerTextField.borderColorConst: textField.activeFocus ?
							  containerTextField.borderColor : Style.inputBorderColor;
		
		border.width: 1;
	}
	
	MouseArea {
		id: mouseArea;
		
		anchors.fill: textField;
		cursorShape: containerTextField.readOnly ? Qt.ArrowCursor : Qt.IBeamCursor;
		
		visible: !containerTextField.readOnly;
		
		acceptedButtons: Qt.RightButton;
		
		onClicked: {
			if (containerTextField.hasActionMenu){
				let point = mapToItem(null, mouse.x, mouse.y);
				
				inputActions.open(point.x, point.y);
			}
		}
	}
	
	InputActions {
		id: inputActions;
		
		onCopyClicked: {
			textField.copy();
		}
		
		onCutClicked: {
			textField.cut();
			
			containerTextField.editingFinished();
		}
		
		onPasteClicked: {
			let oldText = textField.text;
			textField.paste();
			let newText = textField.text;
			if (oldText !== newText){
				containerTextField.editingFinished();
			}
		}
		
		onRemoveClicked: {
			if (textField.selectedText !== ""){
				textField.remove(textField.selectionStart, textField.selectionEnd);
				
				containerTextField.editingFinished();
			}
		}
		
		onSelectAllClicked: {
			textField.selectAll();
		}
	}
	

	TextInput {
		id: textField;
		objectName: "TextInput"
		
		z: parent.z + 1;
		
		anchors.fill: parent;
		anchors.leftMargin: containerTextField.textFieldLeftMargin;
		anchors.rightMargin: containerTextField.textFieldRightMargin + (containerTextField.passwordRevealVisible ? passwordRevealButton.width : 0);
		
		color: containerTextField.fontColor;
		font.pixelSize: containerTextField.textSize;
		font.bold: containerTextField.fontBold;
		font.family: Style.fontFamily;
		
		echoMode: containerTextField.echoMode;
		// Names, identifiers and search words are no prose: nothing corrects them or marks them as misspelled
		inputMethodHints: containerTextField.echoMode === TextInput.Password ? Qt.ImhNone : Qt.ImhNoPredictiveText;
		
		verticalAlignment: TextInput.AlignVCenter;
		selectionColor: Style.textSelectedColor;
		selectByMouse: true;
		clip: true;
		
		activeFocusOnPress: !containerTextField.readOnly;
		// Qt refuses to clear activeFocusOnTab on the focused item (a field turning read-only while edited): keep it until the focus leaves
		activeFocusOnTab: !containerTextField.readOnly || textField.activeFocus;

		onAccepted: {
			containerTextField.accepted();
		}
		
		onTextChanged: {
			if(containerTextField.text !== text){// for web TEMP!!!
				containerTextField.text = text
			}
		}
		
		onTextEdited: {
			// Qt reports the edit before the change of the text
			containerTextField.text = textField.text;
			containerTextField.textEdited();
			
			editingFinishedTimer.restart();
			Events.subscribeEvent("CommitInput", containerTextField.commitInput);
		}
		
		onEditingFinished: {
			containerTextField.editingFinished();
		}
		
		Text {
			id: placeHolder;
			
			anchors.verticalCenter: textField.verticalCenter;
			anchors.left: textField.left;
			anchors.right: textField.right;
			
			font.pixelSize: containerTextField.placeHolderTextSize;
			font.bold: containerTextField.fontBold;
			font.family: Style.fontFamily;
			verticalAlignment: Text.AlignVCenter;
			
			//TODO -> Style
			color: containerTextField.placeHolderFontColor;
			opacity: containerTextField.placeHolderOpacity;
			
			visible: textField.text === "" && !containerTextField.readOnly;
			
			text: containerTextField.placeHolderText;
		}
	}
	
	ToolButton {
		id: passwordRevealButton;
		objectName: "ShowPasswordButton";

		z: textField.z + 1;

		anchors.right: parent.right;
		anchors.rightMargin: Style.marginXXS;
		anchors.verticalCenter: parent.verticalCenter;

		width: Math.max(0, Math.min(containerTextField.height - 2 * Style.marginXXS, Style.buttonWidthL));
		height: width;

		visible: containerTextField.passwordRevealVisible;
		// A helper of the field: Tab goes from field to field
		focusPolicy: Qt.NoFocus;
		tooltipText: containerTextField.echoMode === TextInput.Password ? qsTr("Show password") : qsTr("Hide password");
		iconSource: containerTextField.echoMode === TextInput.Password
					? "../../../" + Style.getIconPath("Icons/ShownPassword", Icon.State.On, Icon.Mode.Normal)
					: "../../../" + Style.getIconPath("Icons/HiddenPassword", Icon.State.On, Icon.Mode.Normal);

		onClicked: {
			containerTextField.echoMode = containerTextField.echoMode === TextInput.Password ? TextInput.Normal : TextInput.Password;
		}
	}

	Timer {
		id: editingFinishedTimer;
		interval: containerTextField.editingFinishedTimerInterval;
		
		onTriggered: {
			if (containerTextField.autoEditingFinished){
				containerTextField.editingFinished();
			}
		}
	}
}
