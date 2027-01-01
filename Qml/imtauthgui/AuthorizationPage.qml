import QtQuick 2.15
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtauthUsersSdl 1.0

Rectangle {
	id: authPageContainer;
	objectName: "AuthorizationPage"

	color: "transparent";

	property string state:"";

	property int mainRadius: Style.radiusL;
	property string mainColor: Style.baseColor

	property bool canRecoveryPassword: true;
	property bool canRegisterUser: true;

	// PasswordPolicyController instance for the sign-up form, injected by the owner.
	property var passwordPolicy: null;

	// Setup service of the second factor (MfaApiClient), given by the application
	property MfaApiClient mfaApiClient: null;

	// Reads the organizations of the user to choose the one to enter after the sign-in (ProfileApiClient contract), given by
	// the application. The implementation only follows the contract, it is not a ProfileApiClient: a typed property refuses it
	property var profileApiClient: null;

	LoginOrganizationChoice {
		id: loginOrganizationChoice;

		profileApiClient: authPageContainer.profileApiClient;
	}

	// The application gives the context property "context"; without it (a test, another host) there is no name
	property string appName: typeof context !== "undefined" && context ? context.appName : ""
	
	property bool isAuthenticating: false;

	// The password was right and the server asks for the code of the second factor
	property bool isMfaStep: false;
	// The external sign-in waits for the code of the second factor
	property bool isExternalMfaStep: false;
	// The code of a new account is asked in its own dialog, one at a time
	property bool isRegistrationConfirmationOpen: false;

	signal login(string login, string password)
	signal registerUser(var userData)

	property bool rememberMe: rememberMeCheckBox.checkState === Qt.Checked

	// The sign-in waits for the system use notification and, if the server asks for it, for its acceptance
	property bool isSystemUseNotificationAccepted: !AuthorizationController.systemUseNotificationLoading && (!AuthorizationController.systemUseNotificationAcknowledgmentRequired || systemUseNotificationCheckBox.checkState === Qt.Checked)

	// Sync rememberMe with AuthorizationController. The choice stays after the page is gone: restoring the old value
	// would forget a remembered sign-in as soon as the session starts
	Binding {
		target: AuthorizationController
		property: "rememberMe"
		value: authPageContainer.rememberMe
		restoreMode: Binding.RestoreNone
	}

	Component.onDestruction: {
		// Its refusal goes with the page, e.g. when the connection is lost
		PopupManager.closeMessage("LoginFailed");

		if (AuthorizationController.organizationChooser === loginOrganizationChoice)
			AuthorizationController.organizationChooser = null;
	}

	Component.onCompleted: {
		AuthorizationController.organizationChooser = loginOrganizationChoice;
		decoratorPause.start();

		// Every sign-in page asks again: the acceptance of an earlier session is not the one of the next user
		AuthorizationController.systemUseNotificationAccepted = false;
		AuthorizationController.loadSystemUseNotification();
		AuthorizationController.loadExternalLoginProviders();

		authPageContainer.state = "unauthorized";
		authPageContainer.isAuthenticating = false;

		passwordTextInput.text = "";
		
		// Restore username from AuthorizationController if "Remember me" is checked
		if (authPageContainer.rememberMe && AuthorizationController.lastUser !== "") {
			loginTextInput.text = AuthorizationController.lastUser;
		}
		else {
			loginTextInput.text = "";
		}
		loginTextInput.forceActiveFocus();
	}

	LocalizationEvent {
		onLocalizationChanged: {
			authPageContainer.onLocalizationChanged(langId);
		}
	}

	function onLocalizationChanged(language){
		titleLogin.text = qsTr("Username or e-mail")
	}

	// Every new attempt starts without the answer to the last one
	onIsAuthenticatingChanged: {
		if (authPageContainer.isAuthenticating){
			PopupManager.closeMessage("LoginFailed");
		}
	}

	// Tells why the sign-in was refused, until the message is closed or the next attempt
	function showRefusal(message){
		PopupManager.addErrorMessage(message, false, "LoginFailed");
	}

	onVisibleChanged: {
		if (authPageContainer.visible){
			loginTextInput.forceActiveFocus();
		}
	}

	Connections {
		target: AuthorizationController;

		function onLoginFailed(message){
			authPageContainer.isAuthenticating = false;
			var errorText = (message && message !== "") ? message : qsTr("Username or password is incorrect");
			// Replaces the reason shown on loading
			PopupManager.closeMessage("SuperuserCheckFailed");
			authPageContainer.showRefusal(errorText);

			// A notification that could not be read is shown as none: read it again, the refusal may be for it
			AuthorizationController.loadSystemUseNotification();

			// Nothing was refused: the same data are sent again when the server is back
			if (AuthorizationController.userTokenProvider.isServerUnreachable){
				return;
			}

			// A wrong code of the second factor: the password stays, only the code is entered again
			if (authPageContainer.isMfaStep){
				mfaCodeInput.text = "";
				mfaCodeInput.forceActiveFocus();

				return;
			}

			// Clear password on error (common good UX: don't leave bad credentials; username stays)
			passwordTextInput.text = "";
			passwordTextInput.forceActiveFocus();
		}

		function onExternalLoginFailed(message){
			authPageContainer.isAuthenticating = false;
			authPageContainer.isExternalMfaStep = false;
			mfaCodeInput.text = "";
			AuthorizationController.loadSystemUseNotification();
		}

		function onExternalLoginMfaRequired(message){
			// The code was asked for already: it was wrong
			if (authPageContainer.isExternalMfaStep){
				authPageContainer.showRefusal(message !== "" ? message : qsTr("The code is not correct"));
			}

			authPageContainer.isAuthenticating = false;
			authPageContainer.isMfaStep = false;
			authPageContainer.isExternalMfaStep = true;
			mfaCodeInput.text = "";
			mfaCodeInput.forceActiveFocus();
		}

		function onExternalProviderRequired(providerId, providerName){
			authPageContainer.isAuthenticating = false;
			passwordTextInput.text = "";
			authPageContainer.showRefusal(qsTr("Your organization signs in with %1. Use the button \"%1\" below.").arg(providerName));
		}

		function onMfaRequired(){
			authPageContainer.isAuthenticating = false;
			authPageContainer.isMfaStep = true;
			mfaCodeInput.text = "";
			mfaCodeInput.forceActiveFocus();
		}

		function onMfaSetupRequired(){
			authPageContainer.isAuthenticating = false;
			ModalDialogManager.openDialog(mfaEnrollmentDialogComp, {"login": loginTextInput.text, "password": passwordTextInput.text, "apiClient": authPageContainer.mfaApiClient});
		}

		function onLoggedIn(){
			PopupManager.closeMessage("LoginFailed");
			// The sign-in goes on until the application replaces this page: a second one would leave the chosen organization
			authPageContainer.isAuthenticating = true;
			authPageContainer.isMfaStep = false;
			authPageContainer.isExternalMfaStep = false;
			mfaCodeInput.text = "";
		}

		function onPasswordChangeRequired(){
			authPageContainer.isAuthenticating = false;
			ModalDialogManager.openDialog(expiredPasswordDialogComp, {});
		}
	}

	function passwordRecovery(){
		ModalDialogManager.openDialog(passwordRecoveryDialogComp, {});
	}

	function setDecorators(){
		if(inputDecoratorLoader1.item && inputDecoratorLoader1.item.rootItem){
			inputDecoratorLoader1.item.rootItem = loginTextInput;
		}
		if(titleDecoratorLoader2.item && inputDecoratorLoader2.item.rootItem){
			titleDecoratorLoader2.item.rootItem = titlePassword;
		}
		if(inputDecoratorLoader2.item && inputDecoratorLoader2.item.rootItem){
			inputDecoratorLoader2.item.rootItem = passwordTextInput;
		}
	}

	Rectangle{
		anchors.fill: parent;
		color: Style.overlayBackgroundColor;
		opacity: 0.5;
	}

	PauseAnimation {
		id: decoratorPause;

		duration: 500;

		onFinished: {
			authPageContainer.setDecorators();
			// Don't steal focus from a field the user (or a test) is already typing into.
			if (!passwordTextInput.activeFocus){
				loginTextInput.forceActiveFocus();
			}
		}
	}

	Component{
		id: emptyDecorator;
		Item{
			property Item rootItem: null;
		}
	}

	MouseArea {
		anchors.fill: parent;

		onClicked: {}
	}

	// With a notice, the code of the second factor or external sign-ins the form can be higher than the window
	Flickable {
		id: pageFlickable;
		objectName: "SignInScroll";

		anchors.fill: parent;

		contentWidth: pageFlickable.width;
		contentHeight: Math.max(pageFlickable.height, loginContainer.height + 2 * Style.marginM);
		// Not automatic: a form that fits again would stay scrolled after the window has grown
		flickableDirection: Flickable.VerticalFlick;
		boundsBehavior: Flickable.StopAtBounds;
	}

	CustomScrollbar {
		anchors.right: pageFlickable.right;
		anchors.top: pageFlickable.top;
		secondSize: Style.spacingS;
		targetItem: pageFlickable;
	}

	Rectangle {
		id: loginContainer;

		parent: pageFlickable.contentItem;

		anchors.horizontalCenter: parent.horizontalCenter;
		anchors.verticalCenter: parent.verticalCenter;

		width: Style.sizeHintM;
		//height: 380;
		height: bodyColumn.height + headerItem.height + Style.marginL;

		radius: authPageContainer.mainRadius;
		color: authPageContainer.mainColor;
		border.width: 1;
		border.color: Style.borderColor;

		clip: true;

		Component {
			id: headerDefaultComp;

			Rectangle{
				id: headerRec;

				width: loginContainer.width;
				height: welcomeText.implicitHeight + Style.marginXXL + Style.marginXL;

				// The card paints the background; an opaque header hid the card border along its sides.
				color: "transparent";

				Text {
					id: welcomeText;

					anchors.top: parent.top;
					anchors.topMargin: Style.marginXXL;
					anchors.left: parent.left;
					anchors.right: parent.right;
					anchors.leftMargin: Style.marginXL;
					anchors.rightMargin: Style.marginXL;

					color: Style.textColor;
					font.family: Style.fontFamily;
					font.pixelSize: Style.fontSizeXXL;

					horizontalAlignment: Text.AlignHCenter;
					wrapMode: Text.Wrap;
					maximumLineCount: 2;
					elide: Text.ElideRight;

					text: authPageContainer.appName !== "" ? qsTr("Welcome to") + " " + authPageContainer.appName : qsTr("Welcome");
				}
			}
		}

		Item{
			id: headerItem;

			width: parent.width;
			height: headerLoader.item ? headerLoader.item.height : Style.itemSizeXL;

			Loader{
				id: headerLoader;

				anchors.horizontalCenter: parent.horizontalCenter;

				sourceComponent: Style.authorizationHeaderDecorator !== undefined ? Style.authorizationHeaderDecorator: headerDefaultComp;

				onLoaded:{
					headerLoader.width = headerLoader.item.width;
				}
			}
		}


		Column {
			id: bodyColumn;

			anchors.top: headerItem.bottom;
			anchors.topMargin: Style.marginL;
			anchors.horizontalCenter: parent.horizontalCenter;

			spacing: Style.marginL;

			// System use notification (IEC 62443-4-2 CR 1.12), shown before the sign-in
			Rectangle {
				id: systemUseNotificationFrame;
				objectName: "SystemUseNotification"

				width: parent.width;
				height: Math.min(systemUseNotificationText.height + 2 * Style.marginM, Style.sizeHintXS);
				visible: AuthorizationController.systemUseNotificationText !== "";

				color: "transparent";
				border.color: Style.borderColor;
				border.width: 1;
				radius: Style.radiusS;

				Flickable {
					id: systemUseNotificationFlickable;
					objectName: "SystemUseNotificationScroll";

					anchors.fill: parent;
					anchors.margins: Style.marginM;
					// The place of the scrollbar
					anchors.rightMargin: Style.marginM + Style.spacingS;

					clip: true;
					contentHeight: systemUseNotificationText.height;
					boundsBehavior: Flickable.StopAtBounds;
					// A long notice is read to the end with the keyboard as well
					activeFocusOnTab: systemUseNotificationFlickable.contentHeight > systemUseNotificationFlickable.height;

					Keys.onUpPressed: {
						systemUseNotificationFlickable.contentY = Math.max(0, systemUseNotificationFlickable.contentY - Style.controlHeightM);
					}

					Keys.onDownPressed: {
						let end = Math.max(0, systemUseNotificationFlickable.contentHeight - systemUseNotificationFlickable.height);
						systemUseNotificationFlickable.contentY = Math.min(end, systemUseNotificationFlickable.contentY + Style.controlHeightM);
					}

					Text {
						id: systemUseNotificationText;

						width: systemUseNotificationFlickable.width;

						color: Style.textColor;
						font.family: Style.fontFamily;
						font.pixelSize: Style.fontSizeM;
						wrapMode: Text.WordWrap;
						// The text is set by the administrators and shown before the sign-in: never as markup
						textFormat: Text.PlainText;

						text: AuthorizationController.systemUseNotificationText;
					}
				}

				CustomScrollbar {
					anchors.right: parent.right;
					anchors.rightMargin: Style.marginXXS;
					anchors.verticalCenter: parent.verticalCenter;
					secondSize: Style.spacingS;
					targetItem: systemUseNotificationFlickable;
				}

				FocusRing {
					active: systemUseNotificationFlickable.activeFocus;
				}
			}

			CheckBox {
				id: systemUseNotificationCheckBox;
				objectName: "SystemUseNotificationCheckBox"

				visible: systemUseNotificationFrame.visible && AuthorizationController.systemUseNotificationAcknowledgmentRequired;
				enabled: !authPageContainer.isAuthenticating;
				checkState: Qt.Unchecked;

				text: qsTr("I have read and accept the notice above");

				onCheckStateChanged: {
					AuthorizationController.systemUseNotificationAccepted = systemUseNotificationCheckBox.checkState === Qt.Checked;
					// The prepared external sign-ins were made before the acceptance
					if (AuthorizationController.systemUseNotificationAccepted){
						PopupManager.closeMessage("LoginFailed");
						AuthorizationController.prepareExternalLogins(false);
					}
				}
			}

			Text {
				id: titleLogin;

				color: Style.textColor;
				font.family: Style.fontFamilyBold;
				font.pixelSize: Style.fontSizeM;

				text: qsTr("Username or e-mail");

				Loader{
					id: titleDecoratorLoader1;

					sourceComponent: Style.inputTitleDecorator !==undefined ? Style.inputTitleDecorator: emptyDecorator;
					onLoaded: {
					}
				}
			}

			CustomTextField {
				id: loginTextInput;
				objectName: "LoginInput"

				width: Style.sizeHintXS;
				height: Style.controlHeightM;

				readOnly: authPageContainer.isAuthenticating;
				placeHolderText: qsTr("Enter your username or e-mail");

				// Another user starts the sign-in from the beginning
				onTextChanged: {
					authPageContainer.isMfaStep = false;
				}

				onAccepted: {
					if (!authPageContainer.isAuthenticating && passwordTextInput.text != "" && loginTextInput.text != ""){
						loginButton.clicked();
					}
					else if(!authPageContainer.isAuthenticating && loginTextInput.text != ""){
						passwordTextInput.forceActiveFocus();
					}
				}

				Loader{
					id: inputDecoratorLoader1;

					sourceComponent: Style.textFieldDecorator !==undefined ? Style.textFieldDecorator: emptyDecorator;
					onLoaded: {
					}
				}
			}

			Text {
				id: titlePassword;

				color: Style.textColor;
				font.family: Style.fontFamilyBold;
				font.pixelSize: Style.fontSizeM;

				text: qsTr("Password");

				Loader{
					id: titleDecoratorLoader2;

					sourceComponent: Style.inputTitleDecorator !==undefined ? Style.inputTitleDecorator: emptyDecorator;
					onLoaded: {
					}
				}
			}

			CustomTextField {
				id: passwordTextInput;
				objectName: "PasswordInput"

				width: Style.sizeHintXS;
				height: Style.controlHeightM;

				readOnly: authPageContainer.isAuthenticating;
				placeHolderText: qsTr("Enter your password");
				// The show-password button is the field's own: it leaves room for it, so nothing covers the button.
				echoMode: TextInput.Password;

				onAccepted: {
					if (!authPageContainer.isAuthenticating && passwordTextInput.text != "" && loginTextInput.text != ""){
						loginButton.clicked();
					}
				}

				Loader{
					id: inputDecoratorLoader2;

					sourceComponent: Style.textFieldDecorator !==undefined ? Style.textFieldDecorator: emptyDecorator;
					onLoaded: {

					}
				}
			}

			Text {
				id: titleMfaCode;

				width: mfaCodeInput.width;
				visible: authPageContainer.isMfaStep || authPageContainer.isExternalMfaStep;

				color: Style.textColor;
				font.family: Style.fontFamilyBold;
				font.pixelSize: Style.fontSizeM;
				wrapMode: Text.WordWrap;

				text: qsTr("Code from your authenticator app or a recovery code");
			}

			CustomTextField {
				id: mfaCodeInput;
				objectName: "MfaCodeInput"

				width: Style.sizeHintXS;
				height: Style.controlHeightM;
				visible: authPageContainer.isMfaStep || authPageContainer.isExternalMfaStep;

				readOnly: authPageContainer.isAuthenticating;
				placeHolderText: qsTr("6-digit code");

				onAccepted: {
					if (!authPageContainer.isAuthenticating && mfaCodeInput.text != ""){
						loginButton.clicked();
					}
				}
			}

			// Modern compact row: Remember me (left) + Password recovery (right)
			// This is a common clean pattern in contemporary login forms.
			Item {
				id: optionsRow;
				width: parent.width;
				height: rememberMeCheckBox.height + 2;
				visible: true;   // remember is always present; recovery visibility is handled on children

				CheckBox {
					id: rememberMeCheckBox;
					objectName: "RememberMeCheckBox"
					anchors.left: parent.left;
					anchors.verticalCenter: parent.verticalCenter;
					checkState: Qt.Checked;
					enabled: !authPageContainer.isAuthenticating;

					text: qsTr("Remember me");
				}

				Text {
					id: titlePasswordRecovery;

					anchors.right: parent.right;
					anchors.verticalCenter: parent.verticalCenter;
					visible: authPageContainer.canRecoveryPassword;

					color: Style.linkColor;
					font.family: Style.fontFamilyBold;
					font.pixelSize: Style.fontSizeM;
					font.underline: true;

					text: qsTr("Forgot password?");

					Loader{
						id: titleDecoratorLoader3;

						sourceComponent: Style.inputTitleDecorator !==undefined ? Style.inputTitleDecorator: emptyDecorator;
						onLoaded: {
						}
					}
				}

				ClickArea {
					id: passwordRecoveryMA;
					objectName: "PasswordRecoveryLink"

					anchors.fill: titlePasswordRecovery;
					anchors.margins: -Style.spacingXS;
					visible: authPageContainer.canRecoveryPassword;
					enabled: !authPageContainer.isAuthenticating;
					onClicked: {
						authPageContainer.passwordRecovery();
					}
				}
			}

			Item {
				id: buttonItem;

				width: parent.width;
				height: buttonContent.height + Style.marginL;
				// Extra bottom space so the Sign in button is not pressed against the bottom of the card.

				Column {
					id: buttonContent;
					anchors.centerIn: parent;
					spacing: Style.marginM;
					width: parent.width;

					Button {
						id: loginButton;
						objectName: "LoginButton"
						anchors.horizontalCenter: parent.horizontalCenter;

						// Full width and primary next to the full-width provider buttons.
						width: externalLoginItem.visible ? parent.width : Style.buttonWidthXXL;
						height: externalLoginItem.visible ? Style.controlHeightL : Style.controlHeightM;
						variant: externalLoginItem.visible ? "primary" : "default";

						enabled: authPageContainer.isExternalMfaStep ? !authPageContainer.isAuthenticating && mfaCodeInput.text != "" : !authPageContainer.isAuthenticating && authPageContainer.isSystemUseNotificationAccepted && loginTextInput.text != "" && passwordTextInput.text != "" && (!authPageContainer.isMfaStep || mfaCodeInput.text != "");

						text: authPageContainer.isMfaStep || authPageContainer.isExternalMfaStep ? qsTr("Verify") : qsTr("Sign in");

						onClicked: {
							// The external account is known already: only its second factor is sent
							if (authPageContainer.isExternalMfaStep){
								authPageContainer.isAuthenticating = true;
								AuthorizationController.completeExternalLoginWithCode(mfaCodeInput.text);

								return;
							}

							// Enter in a field calls this too, also before the notification is read or accepted
							if (AuthorizationController.systemUseNotificationLoading){
								return;
							}

							if (!authPageContainer.isSystemUseNotificationAccepted){
								authPageContainer.showRefusal(qsTr("Accept the notice above to sign in"));

								return;
							}

							authPageContainer.isAuthenticating = true;
							AuthorizationController.mfaCode = authPageContainer.isMfaStep ? mfaCodeInput.text : "";
							authPageContainer.login(loginTextInput.text, passwordTextInput.text)
						}

						// Loading indicator moved inside the button for better UX
						Loading {
							id: loginLoadingIndicator;
							visible: authPageContainer.isAuthenticating;
							anchors.right: parent.right;
							anchors.rightMargin: Style.marginS;
							anchors.verticalCenter: parent.verticalCenter;
							width: Style.iconSizeM;
							height: Style.iconSizeM;
							color: "transparent";
							background.color: "transparent";
							indicatorSize: Style.iconSizeS;
							z: 20;
						}
					}
				}
			}// buttonItem

			// Sign-in with external accounts, shown only when the server offers providers.
			Item {
				id: externalLoginItem;

				width: parent.width;
				height: externalLoginColumn.height;
				visible: AuthorizationController.externalLoginEnabled && AuthorizationController.externalLoginProviders.length > 0;

				Column {
					id: externalLoginColumn;

					width: parent.width;
					spacing: Style.marginM;

					Item {
						id: externalLoginSeparator;

						width: parent.width;
						height: externalLoginSeparatorText.height;

						Rectangle {
							anchors.left: parent.left;
							anchors.right: externalLoginSeparatorText.left;
							anchors.rightMargin: Style.marginM;
							anchors.verticalCenter: parent.verticalCenter;

							height: 1;
							color: Style.borderColor;
						}

						Text {
							id: externalLoginSeparatorText;

							anchors.horizontalCenter: parent.horizontalCenter;

							color: Style.inactiveTextColor;
							font.family: Style.fontFamily;
							font.pixelSize: Style.fontSizeS;

							text: qsTr("or continue with");
						}

						Rectangle {
							anchors.left: externalLoginSeparatorText.right;
							anchors.leftMargin: Style.marginM;
							anchors.right: parent.right;
							anchors.verticalCenter: parent.verticalCenter;

							height: 1;
							color: Style.borderColor;
						}
					}

					Column {
						id: externalLoginButtonsColumn;

						width: parent.width;
						spacing: Style.marginM;

						Repeater {
							id: externalLoginProviderRepeater;

							model: AuthorizationController.externalLoginProviders;

							delegate: ExternalLoginButton {
								objectName: "ExternalLoginButton_" + String(modelData.id);

								width: externalLoginButtonsColumn.width;

								providerName: String(modelData.name);
								providerType: String(modelData.type);
								loading: AuthorizationController.externalLoginInProgress && AuthorizationController.externalLoginProviderId === String(modelData.id);
								enabled: !authPageContainer.isAuthenticating && authPageContainer.isSystemUseNotificationAccepted && !AuthorizationController.externalLoginInProgress;

								onClicked: {
									PopupManager.closeMessage("LoginFailed");
									AuthorizationController.loginWithExternalProvider(String(modelData.id));
								}
							}
						}
					}

					Text {
						id: externalLoginWaitingText;
						objectName: "ExternalLoginWaitingText"

						width: parent.width;
						visible: AuthorizationController.externalLoginInProgress;

						color: Style.textColor;
						font.family: Style.fontFamily;
						font.pixelSize: Style.fontSizeM;
						horizontalAlignment: Text.AlignHCenter;
						wrapMode: Text.WordWrap;

						text: qsTr("Complete the sign-in in the browser window that has opened.");
					}

					Text {
						id: externalLoginCancelText;

						anchors.horizontalCenter: parent.horizontalCenter;
						visible: AuthorizationController.externalLoginInProgress;

						color: Style.linkColor;
						font.family: Style.fontFamilyBold;
						font.pixelSize: Style.fontSizeM;
						font.underline: true;

						text: qsTr("Cancel");

						ClickArea {
							objectName: "ExternalLoginCancel"

							anchors.fill: parent;
							anchors.margins: -Style.spacingXS;

							onClicked: {
								AuthorizationController.cancelExternalLogin();
								authPageContainer.isExternalMfaStep = false;
								authPageContainer.isAuthenticating = false;
							}
						}
					}
				}
			}

			// Register link placed below the main button - cleaner modern pattern
			// (less clutter above the primary action).
			Item {
				id: registerItem;
				width: parent.width;
				height: registerUserText.height + Style.marginM;
				visible: authPageContainer.canRegisterUser;

				Text {
					id: registerUserText;

					anchors.horizontalCenter: parent.horizontalCenter;
					anchors.bottom: parent.bottom;

					color: Style.linkColor;
					font.family: Style.fontFamilyBold;
					font.pixelSize: Style.fontSizeM;
					font.underline: true;

					text: qsTr("Sign up");

					Loader{
						sourceComponent: Style.inputTitleDecorator !==undefined ? Style.inputTitleDecorator: emptyDecorator;
						onLoaded: {
						}
					}
				}

				ClickArea {
					anchors.fill: registerUserText;
					anchors.margins: -Style.spacingXS;
					objectName: "RegisterUser"
					enabled: !authPageContainer.isAuthenticating;
					onClicked: {
						ModalDialogManager.openDialog(registerDialogComp, {});
					}
				}
			}

			// Small bottom spacer so the last element (button or Register) never feels
			// pressed against the bottom edge of the card. Modern cards need breathing room.
			Item {
				width: 1;
				height: Style.marginM;
			}
		}//bodyColumn
	}

	// The expired password is changed with the one just entered, then the login is repeated with the new one.
	Component {
		id: expiredPasswordDialogComp;
		ChangePasswordDialog {
			// Neutral: the password may be expired as well as one that was given out for the first login
			title: qsTr("Set a new password");
			currentPasswordInputVisible: false;
			login: loginTextInput.text;
			knownPassword: passwordTextInput.text;
			policy: authPageContainer.passwordPolicy;
			onPasswordChanged: {
				passwordTextInput.text = newPassword;
				authPageContainer.isAuthenticating = true;
				authPageContainer.login(loginTextInput.text, newPassword);
			}
			onFinished: {
				if (buttonId === Enums.cancel || buttonId === Enums.close){
					passwordTextInput.text = "";
					passwordTextInput.forceActiveFocus();
				}
			}
		}
	}

	Component{
		id: passwordRecoveryDialogComp;
		PasswordRecoveryDialog {
			id: passwordRecoveryDialog;

			onPasswordRecovered: {
				loginTextInput.text = passwordRecoveryDialog.login;
				passwordTextInput.text = "";
				passwordTextInput.forceActiveFocus();
			}
		}
	}

	// After the setup the sign-in goes on with a code of the new second factor
	Component {
		id: mfaEnrollmentDialogComp;
		MfaEnrollmentDialog {
			id: mfaEnrollmentDialog;

			onFinished: {
				if (buttonId === Enums.close){
					authPageContainer.isMfaStep = mfaEnrollmentDialog.isCompleted;
					if (mfaEnrollmentDialog.isCompleted){
						mfaCodeInput.text = "";
						mfaCodeInput.forceActiveFocus();
					}
					else{
						passwordTextInput.text = "";
						passwordTextInput.forceActiveFocus();
					}
				}
			}
		}
	}

	Component {
		id: registerDialogComp;
		Dialog {
			id: registerDialog;
			// Sized to the form: as wide as a compact dialog, as tall as its fields, scrolling only when the window is shorter.
			width: Math.min(ModalDialogManager.activeView.width - 2 * Style.marginXL, Style.sizeHintXL);
			title: qsTr("Sign up");
			canMove: false;
			notClosingButtons: Enums.save;

			UserData {
				id: userDataModel;
				m_id: UuidGenerator.generateUUID();
			}

			Connections {
				target: AuthorizationController;

				function onRegisterSuccessfully(){
					// The new user signs in next, only the password is missing
					loginTextInput.text = userDataModel.m_username;
					passwordTextInput.text = "";
					registerDialog.finished(Enums.close);
					passwordTextInput.forceActiveFocus();
				}

				function onRegistrationConfirmationRequired(registrationId){
					registerDialog.buttons.setButtonState(Enums.save, true);
					if (!authPageContainer.isRegistrationConfirmationOpen){
						authPageContainer.isRegistrationConfirmationOpen = true;
						ModalDialogManager.openDialog(confirmRegistrationDialogComp, {"registrationId": registrationId, "userData": userDataModel});
					}
				}

				function onRegisterFailed(message, violatedRules){
					registerDialog.buttons.setButtonState(Enums.save, true);
					let fallback = message !== "" ? message : qsTr("Unable to register the user");
					PopupManager.addErrorMessage(
								authPageContainer.passwordPolicy
									? authPageContainer.passwordPolicy.describeFailure(violatedRules, fallback)
									: fallback,
								true, "RegisterUserError");
				}
			}

			Component.onCompleted: {
				addButton(Enums.save, qsTr("Sign up"), true);
				addButton(Enums.close, qsTr("Close"), true);
			}

			Keys.onPressed: {
				if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter) && registerDialog.buttonIsEnabled(Enums.save)){
					event.accepted = true;
					registerDialog.finished(Enums.save);
				}
			}

			contentComp: Component {
				Item {
					width: registerDialog.width;
					height: Math.min(userGeneralEditor.height + 2 * Style.marginL, ModalDialogManager.activeView.height - 2 * Style.marginXL - 2 * Style.controlHeightL - Style.marginL * 2);

					property alias editor: userGeneralEditor;

					clip: true;

					CustomScrollbar {
						id: scrollbar;

						z: parent.z + 1;

						anchors.right: parent.right;
						anchors.top: flickable.top;
						anchors.bottom: flickable.bottom;

						secondSize: Style.marginM;
						targetItem: flickable;

						radius: 2;
					}

					Flickable {
						id: flickable;
						anchors.top: parent.top;
						anchors.topMargin: Style.marginL;
						anchors.left: parent.left;
						anchors.leftMargin: Style.marginXL;
						anchors.right: parent.right
						anchors.rightMargin: Style.marginXL;
						height: parent.height - Style.marginL;

						contentHeight: userGeneralEditor.height;
						contentWidth: width;

						UserGeneralEditor {
							id: userGeneralEditor;
							width: flickable.width;
							userData: userDataModel;
							passwordPolicy: authPageContainer.passwordPolicy;
							deferValidationErrors: true;

							Component.onCompleted: {
								userGeneralEditor.usernameInput.forceActiveFocus();
							}

							onEmitUpdateModel: {
								userGeneralEditor.updateModel();
							}
						}
					}
				}
			}

			onFinished: {
				if (buttonId === Enums.save){
					// Shows what is missing instead of sending a form the server would reject.
					let editor = registerDialog.contentItem ? registerDialog.contentItem.editor : null;
					if (editor){
						editor.revealValidationErrors();
						if (!editor.inputsAcceptable()){
							editor.focusFirstError();
							return;
						}

						// The click on the button does not wait until the last edited field has reported its text
						editor.updateModel();
					}

					registerDialog.buttons.setButtonState(Enums.save, false);
					authPageContainer.registerUser(userDataModel)
				}
			}
		}
	}

	// The account is created only when the code sent to its e-mail is entered
	Component {
		id: confirmRegistrationDialogComp;
		Dialog {
			id: confirmRegistrationDialog;
			width: Math.min(ModalDialogManager.activeView.width - 2 * Style.marginXL, Style.sizeHintXL);
			title: qsTr("Confirm your e-mail");
			canMove: false;
			notClosingButtons: Enums.save;

			property string registrationId: "";
			property var userData: null;
			property string code: "";
			property string codeRefusal: "";

			Connections {
				target: AuthorizationController;

				// The answer to "Send the code again"
				function onRegistrationConfirmationRequired(registrationId){
					confirmRegistrationDialog.registrationId = registrationId;
					confirmRegistrationDialog.codeRefusal = "";
					PopupManager.addInfoMessage(qsTr("A new code is on its way to your e-mail"), true, "RegistrationCodeSent");
				}

				function onRegistrationConfirmationFailed(message){
					confirmRegistrationDialog.buttons.setButtonState(Enums.save, true);
					confirmRegistrationDialog.codeRefusal = message !== "" ? message : qsTr("Unable to confirm the e-mail");
				}

				function onRegisterSuccessfully(){
					confirmRegistrationDialog.finished(Enums.close);
				}
			}

			Component.onCompleted: {
				addButton(Enums.save, qsTr("Confirm"), false);
				addButton(Enums.close, qsTr("Close"), true);
			}

			Keys.onPressed: {
				if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter) && confirmRegistrationDialog.buttonIsEnabled(Enums.save)){
					event.accepted = true;
					confirmRegistrationDialog.finished(Enums.save);
				}
			}

			contentComp: Component {
				Item {
					width: confirmRegistrationDialog.width;
					height: codeGroup.height + 2 * Style.marginL;

					GroupElementView {
						id: codeGroup;

						anchors.top: parent.top;
						anchors.topMargin: Style.marginL;
						anchors.left: parent.left;
						anchors.leftMargin: Style.marginXL;
						anchors.right: parent.right;
						anchors.rightMargin: Style.marginXL;

						TextInputElementView {
							id: codeInput;
							objectName: "RegistrationCodeInput";
							name: qsTr("Code");
							placeHolderText: qsTr("Enter the code");
							// The letter is sent in the background: whether it went out is known only to the log of the server
							description: qsTr("The code is on its way to %1. The account is created when you enter it. If no letter arrives in a few minutes, check the address, send the code again or ask the administrator.").arg(confirmRegistrationDialog.userData ? confirmRegistrationDialog.userData.m_email : "");
							refusalText: confirmRegistrationDialog.codeRefusal;

							Component.onCompleted: {
								codeInput.forceActiveFocus();
							}

							onTextChanged: {
								confirmRegistrationDialog.code = codeInput.text;
								confirmRegistrationDialog.setButtonEnabled(Enums.save, codeInput.text !== "");
							}

							onTextEdited: {
								confirmRegistrationDialog.codeRefusal = "";
							}
						}

						ButtonElementView {
							id: resendButton;
							name: qsTr("Send the code again");
							text: qsTr("Send");

							onClicked: {
								AuthorizationController.registerUser(confirmRegistrationDialog.userData);
							}
						}
					}
				}
			}

			onFinished: {
				if (buttonId === Enums.save){
					confirmRegistrationDialog.buttons.setButtonState(Enums.save, false);
					AuthorizationController.confirmRegistration(confirmRegistrationDialog.registrationId, confirmRegistrationDialog.code);
				}
				else{
					authPageContainer.isRegistrationConfirmationOpen = false;
				}
			}
		}
	}
}
