import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0

Column {
	id: root;
	spacing: Style.marginXL;
	property alias oldPassword: currentPasswordInput.text;
	property alias newPassword: newPasswordInput1.text;
	property bool accepted: false;
	property bool currentPasswordInputVisible: true;
	property string login: "";
	property string errorText: "";
	// The refusal of the server, shown at the field until it is edited
	property string currentPasswordRefusal: "";
	property string newPasswordRefusal: "";
	property string mfaCodeRefusal: "";
	// Code of the second factor, asked for once the server needs it
	property bool mfaCodeInputVisible: false;
	property alias mfaCode: mfaCodeInput.text;
	// Told under the fields, e.g. that the password is only temporary
	property string hint: "";

	// PasswordPolicyController instance, injected by the owning view. Without it
	// only the "passwords match" check applies.
	property var policy: null;

	onFocusChanged: {
		if (root.focus){
			currentPasswordInput.focus = root.focus;
		}
	}

	function refuseCurrentPassword(reason){
		root.currentPasswordRefusal = reason;
		currentPasswordInput.forceActiveFocus();
	}

	function refuseNewPassword(reason){
		root.newPasswordRefusal = reason;
		newPasswordInput1.forceActiveFocus();
	}

	// The first time without a reason: the user has made no mistake yet
	function askForMfaCode(reason){
		root.mfaCodeInputVisible = true;
		mfaCodeInput.text = "";
		root.mfaCodeRefusal = reason;
		root.checkPassword();
		mfaCodeInput.forceActiveFocus();
	}

	function checkPassword(){
		let matching = newPasswordInput1.text !== "" && newPasswordInput1.text == newPasswordInput2.text;
		let violatedRules = root.policy ? root.policy.validate(root.login, newPasswordInput1.text) : [];

		root.accepted = matching && (!root.policy || root.policy.loaded) && (violatedRules.length === 0) &&
					(!root.currentPasswordInputVisible || currentPasswordInput.text !== "") &&
					(!root.mfaCodeInputVisible || mfaCodeInput.text.trim() !== "");

		if (!matching && newPasswordInput2.text !== ""){
			root.errorText = qsTr("Passwords don't match");
		}
		else{
			root.errorText = "";
		}

		let passwordAccepted = root.accepted || (root.mfaCodeInputVisible && matching && violatedRules.length === 0);
		newPasswordInput1.acceptableInput = passwordAccepted;
		newPasswordInput2.acceptableInput = passwordAccepted;

		newPasswordInput2.bottomComp = (root.errorText === "") ? null : errorComp;
	}

	Component.onCompleted: {
		if (root.policy){
			root.policy.load();
		}

		if (currentPasswordInputVisible){
			currentPasswordInput.forceActiveFocus();
		}
		else{
			newPasswordInput1.forceActiveFocus();
		}
	}

	// The policy usually arrives after the field was built, so re-check what is typed.
	Connections {
		target: root.policy ? root.policy : null;

		function onPolicyReceived() {
			root.checkPassword();
		}
	}

	Component {
		id: errorComp;

		Text {
			text: root.errorText;
			wrapMode: Text.WordWrap;
			color: Style.errorTextColor;
			font.family: Style.fontFamily;
			font.pixelSize: Style.fontSizeM;
		}
	}
	
	TextInputElementView {
		id: currentPasswordInput;
		objectName: "CurrentPasswordInput";
		width: parent.width;
		refusalText: root.currentPasswordRefusal;
		name: qsTr("Current password");
		echoMode: TextInput.Password;
		placeHolderText: qsTr("Enter the current password");
		visible: root.currentPasswordInputVisible;
		
		onTextEdited: {
			root.currentPasswordRefusal = "";
		}

		onTextChanged: {
			root.checkPassword();
		}
	}
	
	GroupElementView {
		id: oldPasswordGroup;
		width: parent.width;
		TextInputElementView {
			id: newPasswordInput1;
			objectName: "NewPasswordInput";
			refusalText: root.newPasswordRefusal;
			name: qsTr("New password");
			echoMode: TextInput.Password;
			placeHolderText: qsTr("Enter the new password");
			readOnly: currentPasswordInput.visible && currentPasswordInput.text === "";
			onTextEdited: {
				root.newPasswordRefusal = "";
			}
			onTextChanged: {
				root.checkPassword();
			}
		}
		
		TextInputElementView {
			id: newPasswordInput2;
			objectName: "ConfirmPasswordInput";
			name: qsTr("Confirm password");
			echoMode: TextInput.Password;
			placeHolderText: qsTr("Confirm password");
			readOnly: newPasswordInput1.readOnly;
			onTextChanged: {
				root.checkPassword();
			}
		}
	}

	PasswordRequirementsView {
		width: parent.width;
		policy: root.policy;
		login: root.login;
		password: newPasswordInput1.text;
	}

	GroupElementView {
		width: parent.width;
		visible: root.mfaCodeInputVisible;

		TextInputElementView {
			id: mfaCodeInput;
			objectName: "MfaCodeInput";
			visible: root.mfaCodeInputVisible;
			refusalText: root.mfaCodeRefusal;
			name: qsTr("Security code");
			description: qsTr("Code from your authenticator app or a recovery code");
			placeHolderText: qsTr("6-digit code");

			onTextEdited: {
				root.mfaCodeRefusal = "";
			}

			onTextChanged: {
				root.checkPassword();
			}
		}
	}

	BaseText {
		objectName: "PasswordHint";
		width: parent.width;
		visible: root.hint !== "";
		wrapMode: Text.WordWrap;
		color: Style.inactiveTextColor;
		text: root.hint;
	}
}


