import QtQuick 2.15
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtauthUsersSdl 1.0

Column {
	id: container;
	spacing: Style.marginXL;

	property UserData userData;
	property bool readOnly: false;

	// PasswordPolicyController instance, injected by the owning view.
	property var passwordPolicy: null;

	signal emitUpdateModel();
	signal emitUpdateGui();
	signal unlockAccountRequested();
	// An administrator asked to remove the second factor of this user (lost phone)
	signal resetMfaRequested();

	// The editor shows a stored user in the administration; the server allows the reset to administrators only
	property bool canResetMfa: false;

	// The unlock request of the superuser is running.
	property alias accountUnlocking: accountLockBanner.unlocking;

	property alias usernameInput: usernameInput_;
	property alias nameInput: nameInput_;
	property alias mailInput: mailInput_;
	property alias passwordInput: passwordInput_;
	property alias confirmPasswordInput: confirmPassword;
	property alias changePasswordButton: changePasswordButton_;

	property bool canHideGroup: true;

	property bool showAccountEnabled: false;

	// Mirrors the server side guard: only the superuser may enable or disable an account,
	// so for everyone else the switch is absent and the model keeps the stored state.
	readonly property bool accountEnabledAvailable: container.showAccountEnabled && AuthorizationController.loggedUserIsSuperuser();

	property bool updatingGui: false;

	// Validation messages appear only once a field is edited or revealValidationErrors() is called (on a save).
	property bool deferValidationErrors: true;

	// The reset names whose password it is
	function resetPasswordTitle(){
		var name = container.userData ? (container.userData.m_name || container.userData.m_username || "") : "";
		return name !== "" ? qsTr("Reset password: %1").arg(name) : qsTr("Reset Password");
	}

	function revealValidationErrors(){
		usernameInput_.revealError();
		nameInput_.revealError();
		mailInput_.revealError();
		if (confirmPassword.visible){
			confirmPassword.revealError();
			passwordGroup.checkPassword();
		}
	}

	function inputsAcceptable(){
		return usernameInput_.acceptableInput && nameInput_.acceptableInput && mailInput_.acceptableInput
				&& (!passwordInput_.visible || container.passwordAccepted());
	}

	function updateGui(){
		if (!container.userData){
			return
		}

		container.updatingGui = true;

		usernameInput_.text = container.userData.m_username;
		nameInput_.text = container.userData.m_name;
		mailInput_.text = container.userData.m_email;
		passwordInput_.text = container.userData.m_password;
		if (container.accountEnabledAvailable){
			enabledSwitch_.checked = container.userData.m_enabled === false ? false : true;
		}

		let accountLock = container.userData.hasAccountLock() ? container.userData.m_accountLock : null;
		accountLockBanner.locked = accountLock ? accountLock.m_locked === true : false;
		accountLockBanner.remainingSecs = accountLock && accountLock.hasRemainingSecs() ? accountLock.m_remainingSecs : -1;

		container.updatingGui = false;
	}

	function passwordAccepted(){
		if (passwordInput_.text === "" || passwordInput_.text !== confirmPassword.text){
			return false;
		}

		let violatedRules = container.passwordPolicy ? container.passwordPolicy.validate(usernameInput_.text, passwordInput_.text) : [];

		return (!container.passwordPolicy || container.passwordPolicy.loaded) && violatedRules.length === 0;
	}

	function updateModel(){
		if (!container.userData){
			return
		}

		container.userData.m_username = usernameInput_.text;
		container.userData.m_name = nameInput_.text;
		container.userData.m_email = mailInput_.text;
		// An unconfirmed or rejected password never reaches the model, so the account cannot be saved with it.
		if (passwordInput_.visible){
			container.userData.m_password = container.passwordAccepted() ? passwordInput_.text : "";
		}
		if (container.accountEnabledAvailable){
			container.userData.m_enabled = enabledSwitch_.checked;
		}
	}

	AccountLockBanner {
		id: accountLockBanner;

		objectName: "AccountLockBanner";
		width: parent.width;
		// Mirrors the server side guard of UnlockUser
		canUnlock: AuthorizationController.loggedUserIsSuperuser() && !container.readOnly;

		onUnlockRequested: {
			container.unlockAccountRequested();
		}
	}

	GroupElementView {
		id: generalGroup;

		width: parent.width;

		TextInputElementView {
			id: usernameInput_;

			// Test instrumentation: matches the AccountEditor/DeviceEditor/etc. convention of an
			// explicit per-field objectName on the ElementView usage site. Inert.
			objectName: "UsernameInput";

			name: qsTr("Username");
			isRequired: true;
			placeHolderText: qsTr("Enter the username");
			readOnly: container.readOnly;
			showErrorWhenInvalid: true;
			deferErrorUntilEdited: container.deferValidationErrors;
			errorText: qsTr("Please enter the username");
			textInputValidator: notEmptyRegexp;

			onEditingFinished: {
				let oldText = container.userData.m_username;
				if (oldText && oldText !== usernameInput_.text || !oldText && usernameInput_.text !== ""){

					container.emitUpdateModel();
				}
			}

		}

		NotBlankValidator {
			id: notEmptyRegexp;
		}

		TextInputElementView {
			id: nameInput_;

			// Test instrumentation - see usernameInput_'s comment above. Inert.
			objectName: "UserNameInput";

			name: qsTr("Name");
			isRequired: true;
			placeHolderText: qsTr("Enter the name");
			readOnly: container.readOnly;
			showErrorWhenInvalid: true;
			deferErrorUntilEdited: container.deferValidationErrors;
			errorText: qsTr("Please enter the name");
			textInputValidator: notEmptyRegexp;

			onEditingFinished: {
				let oldText = container.userData.m_name;
				if (oldText && oldText !== nameInput_.text || !oldText && nameInput_.text !== ""){
					container.emitUpdateModel();
				}
			}

		}

		RegularExpressionValidator {
			id: mailValid;

			regularExpression: /\w+([-+.']\w+)*@\w+([-.]\w+)*\.\w+([-.]\w+)*/;
		}

		TextInputElementView {
			id: mailInput_;

			// Test instrumentation - see usernameInput_'s comment above. Inert.
			objectName: "MailInput";

			name: qsTr("Email Address");
			isRequired: true;
			textInputValidator: mailValid;

			placeHolderText: qsTr("Enter the email");
			readOnly: container.readOnly;
			showErrorWhenInvalid: true;
			deferErrorUntilEdited: container.deferValidationErrors;
			// An empty field and a malformed address fail the same check: the text names both
			errorText: mailInput_.text.trim() === "" ? qsTr("Enter the email") : qsTr("Enter the email in the form name@example.com");
			onEditingFinished: {
				container.emitUpdateModel();
			}

		}

		SwitchElementView {
			id: enabledSwitch_;

			// Test instrumentation - see usernameInput_'s comment above. Inert.
			objectName: "AccountEnabledSwitch";

			name: qsTr("Account enabled");
			description: qsTr("Disabled accounts cannot log in");
			visible: container.accountEnabledAvailable;
			readOnly: container.readOnly;

			onCheckedChanged: {
				if (container.updatingGui){
					return;
				}

				container.emitUpdateModel();
			}
		}
	}

	GroupElementView {
		id: passwordGroup;
		width: parent.width;

		property string policyErrorText: "";

		Connections {
			target: container.passwordPolicy;

			function onPolicyReceived(){
				if (passwordInput_.visible && container.userData && passwordInput_.text !== ""){
					passwordGroup.checkPassword();
				}
			}
		}

		Component.onCompleted: {
			if (container.passwordPolicy){
				container.passwordPolicy.load();
			}
		}

		Component {
			id: policyErrorComp;

			Text {
				text: passwordGroup.policyErrorText;
				wrapMode: Text.WordWrap;
				color: Style.errorTextColor;
				font.family: Style.fontFamily;
				font.pixelSize: Style.fontSizeM;
			}
		}

		Component {
			id: errorComp;

			Text {
				text: qsTr("Passwords don't match");
				color: Style.errorTextColor;
				font.family: Style.fontFamily;
				font.pixelSize: Style.fontSizeM;
			}
		}

		Component {
			id: emptyPasswordErrorComp;

			Text {
				text: qsTr("Passwords don't match");
				color: Style.errorTextColor;
				font.family: Style.fontFamily;
				font.pixelSize: Style.fontSizeM;
			}
		}

		Component {
			id: emptyComp;

			BaseText {
			}
		}

		function checkPassword(){
			// No password yet: told after an edit of the confirmation or a save
			if (passwordInput_.text === ""){
				confirmPassword.bottomComp = container.deferValidationErrors && !confirmPassword.errorRevealed ? emptyComp : emptyPasswordErrorComp;
				return;
			}

			// A sign-up form does not call the passwords different before the confirmation was typed.
			if (container.deferValidationErrors && confirmPassword.text === "" && !confirmPassword.errorRevealed){
				confirmPassword.bottomComp = emptyComp;
				return;
			}

			if (passwordInput_.text !== confirmPassword.text){
				confirmPassword.bottomComp = errorComp;

				return;
			}

			let login = container.userData ? container.userData.m_username : "";
			let violatedRules = container.passwordPolicy ? container.passwordPolicy.validate(login, passwordInput_.text) : [];
			if (violatedRules.length > 0){
				passwordGroup.policyErrorText = container.passwordPolicy.describeFailure(violatedRules, "");
				confirmPassword.bottomComp = policyErrorComp;

				return;
			}

			confirmPassword.bottomComp = emptyComp;

			let oldText = container.userData.m_password;
			if (oldText && oldText !== passwordInput_.text || !oldText && passwordInput_.text !== ""){
				container.emitUpdateModel();
			}
		}

		TextInputElementView {
			id: passwordInput_;
			// Test instrumentation - see usernameInput_'s comment above. Inert.
			objectName: "PasswordInput";
			name: qsTr("Password");
			isRequired: true;
			placeHolderText: qsTr("Enter the password");
			bottomComp: Component {
				PasswordRequirementsView {
					width: parent.width;
					policy: container.passwordPolicy;
					login: usernameInput_.text;
					password: passwordInput_.text;
				}
			}
			echoMode: TextInput.Password;
			readOnly: container.readOnly;
			visible: passwordGroup.visible;
			onEditingFinished: {
				passwordGroup.checkPassword();
			}

		}

		TextInputElementView {
			id: confirmPassword;
			// Test instrumentation - see usernameInput_'s comment above. Inert.
			objectName: "ConfirmPasswordInput";
			name: qsTr("Confirm password");
			echoMode: TextInput.Password;
			placeHolderText: qsTr("Confirm password");
			readOnly: container.readOnly;
			visible: passwordInput_.visible;
			showErrorWhenInvalid: true;
			deferErrorUntilEdited: container.deferValidationErrors;
			errorText: qsTr("Please enter the password");
			textInputValidator: notEmptyRegexp;
			onEditingFinished: {
				passwordGroup.checkPassword();
			}
		}

		ElementView {
			id: changePasswordButton_;
			name: qsTr("Change password");
			visible: false;

			controlComp: Component {
				Button {
					width: Style.buttonWidthXXL;
					height: Style.controlHeightM;
					objectName: "ChangePasswordCommand";
					text: AuthorizationController.loggedUserIsSuperuser() ? qsTr("Reset password") : qsTr("Change password");
					onClicked: {
						ModalDialogManager.openDialog(changePasswordComp, {});
					}
				}
			}

			Component {
				id: changePasswordComp;
				ChangePasswordDialog {
					title: currentPasswordInputVisible ? qsTr("Change Password") : container.resetPasswordTitle();
					currentPasswordInputVisible: !AuthorizationController.loggedUserIsSuperuser();
					okText: currentPasswordInputVisible ? qsTr("Change Password") : qsTr("Reset password");
					note: qsTr("The password changes at once. Other changes on this page are not saved with it.");
					login: container.userData ? container.userData.m_username : "";
					policy: container.passwordPolicy;
					onFinished: {
						if (buttonId == Enums.save){
							passwordChangeConnections.enabled = true;
							AuthorizationController.changePassword(container.userData.m_username, contentItem.oldPassword, contentItem.newPassword);
						}
					}
				}
			}

			Connections {
				id: passwordChangeConnections;
				target: AuthorizationController;
				enabled: false;

				function onChangePasswordFailed(message, violatedRules) {
					passwordChangeConnections.enabled = false;

					let fallback = qsTr("Unable to change the password.");
					if (AuthorizationController.loggedUserIsSuperuser() && violatedRules && violatedRules.indexOf("InvalidCredentials") >= 0){
						PopupManager.addErrorMessage(qsTr("The password reset could not be authorized."), true);
						return;
					}
					PopupManager.addErrorMessage(
								container.passwordPolicy
									? container.passwordPolicy.describeFailure(violatedRules, fallback)
									: fallback,
								true);
				}

				function onChangePasswordSuccessfully() {
					passwordChangeConnections.enabled = false;
					PopupManager.addInfoMessage(qsTr("The password was changed."), true);
				}
			}
		}

		ElementView {
			id: resetMfaElement_;
			objectName: "ResetMfaElement";

			name: qsTr("Two-factor authentication");
			visible: container.canResetMfa && !container.readOnly;

			controlComp: Component {
				Button {
					width: Style.buttonWidthXXL;
					height: Style.controlHeightM;
					text: qsTr("Reset");
					onClicked: {
						ModalDialogManager.showConfirmationDialog(
									qsTr("Reset two-factor authentication"),
									qsTr("The user signs in with the password only and sets up a new authenticator app. Continue?"),
									function(result){
										if (result === Enums.yes){
											container.resetMfaRequested();
										}
									});
					}
				}
			}
		}
	}
}
