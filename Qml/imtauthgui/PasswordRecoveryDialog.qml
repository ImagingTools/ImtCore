import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtauthUsersSdl 1.0
import imtguigql 1.0

Dialog {
	id: passwordRecoveryDialog;

	property string permissionPath: ""
	readonly property real availableWidth: ModalDialogManager.activeView ? ModalDialogManager.activeView.width : Style.sizeHintXL

	width: Math.min(availableWidth - 2 * Style.marginXL, Style.sizeHintXL);

	title: qsTr("Password Recovery");
	canMove: false;
	notClosingButtons: Enums.yes;

	// 0 - the e-mail, 2 - the code, 3 - the new password
	property int currentIndex: 0;
	property Component pageComp: emailPageComp;
	// The fields of the open page are filled in
	property bool pageAccepted: false;
	// The server has not answered yet
	property bool isWaiting: false;

	property string login: "";
	property string email: "";
	property string code: "";
	property string codeRefusal: "";
	property string newPassword: "";
	property int defaultSecs: 60;
	property int secs: defaultSecs;

	signal passwordRecovered();
	// The server does not take the new password
	signal passwordRefused(string reason);

	function openPage(index){
		passwordRecoveryDialog.pageAccepted = false;
		if (index === 0){
			passwordRecoveryDialog.setButtonName(Enums.yes, qsTr("Check the email"));
			passwordRecoveryDialog.pageComp = emailPageComp;
		}
		else if (index === 2){
			passwordRecoveryDialog.setButtonName(Enums.yes, qsTr("Check the code"));
			passwordRecoveryDialog.pageComp = codePageComp;
		}
		else if (index === 3){
			passwordRecoveryDialog.setButtonName(Enums.yes, qsTr("Change password"));
			passwordRecoveryDialog.pageComp = passwordPageComp;
		}
		passwordRecoveryDialog.currentIndex = index;
	}

	function refuseCode(){
		passwordRecoveryDialog.codeRefusal = qsTr("The code is wrong or expired. Check it or send a new code.");
		if (passwordRecoveryDialog.currentIndex !== 2){
			passwordRecoveryDialog.openPage(2);
		}
	}

	function updateButton(){
		passwordRecoveryDialog.setButtonEnabled(Enums.yes, passwordRecoveryDialog.pageAccepted && !passwordRecoveryDialog.isWaiting);
	}

	onPageAcceptedChanged: {
		passwordRecoveryDialog.updateButton();
	}

	onIsWaitingChanged: {
		passwordRecoveryDialog.updateButton();
	}

	Keys.onPressed: {
		if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter) && passwordRecoveryDialog.buttonIsEnabled(Enums.yes)){
			event.accepted = true;
			passwordRecoveryDialog.finished(Enums.yes);
		}
	}

	contentComp: Component {
		Item {
			width: passwordRecoveryDialog.width;
			height: pageLoader.height + 2 * Style.marginL;

			Loader {
				id: pageLoader;

				anchors.top: parent.top;
				anchors.topMargin: Style.marginL;
				anchors.left: parent.left;
				anchors.leftMargin: Style.marginXL;
				anchors.right: parent.right;
				anchors.rightMargin: Style.marginXL;

				sourceComponent: passwordRecoveryDialog.pageComp;
			}

			Loading {
				anchors.fill: parent;
				visible: passwordRecoveryDialog.isWaiting;
				background.opacity: 0;
			}
		}
	}

	Component.onCompleted: {
		addButton(Enums.yes, qsTr("Check the email"), false);
		addButton(Enums.cancel, qsTr("Cancel"), true);
	}

	onFinished: {
		if (buttonId !== Enums.yes || passwordRecoveryDialog.isWaiting){
			return;
		}

		passwordRecoveryDialog.isWaiting = true;
		if (currentIndex === 0){
			checkEmailRequestSender.send();
		}
		else if (currentIndex === 2){
			checkEmailCodeRequestSender.send();
		}
		else if (currentIndex === 3){
			changePasswordRequestSender.send();
		}
	}

	Component {
		id: emailPageComp;

		GroupElementView {
			TextInputElementView {
				id: emailElementView;
				objectName: "EmailInput"
				placeHolderText: qsTr("Enter the email");
				name: qsTr("Email");
				description: qsTr("Enter the email address that was specified on your account, a code will be sent to it");
				text: passwordRecoveryDialog.email;

				textInputValidator: MailRegExpValidator {}
				showErrorWhenInvalid: true;
				deferErrorUntilEdited: true;
				errorText: qsTr("Please enter the valid email");

				Component.onCompleted: {
					passwordRecoveryDialog.pageAccepted = emailElementView.acceptableInput;
					emailElementView.forceActiveFocus();
				}

				onTextChanged: {
					passwordRecoveryDialog.email = text;
				}

				onAcceptableInputChanged: {
					passwordRecoveryDialog.pageAccepted = emailElementView.acceptableInput;
				}
			}
		}
	}

	Component {
		id: codePageComp;

		GroupElementView {
			TextInputElementView {
				id: codeElementView;
				objectName: "RecoveryCodeInput"
				placeHolderText: qsTr("Enter the code");
				name: qsTr("Code");
				description: qsTr("Please enter the code sent to your email");
				text: passwordRecoveryDialog.code;
				refusalText: passwordRecoveryDialog.codeRefusal;

				Component.onCompleted: {
					codeElementView.forceActiveFocus();
				}

				onTextChanged: {
					passwordRecoveryDialog.code = text;
					passwordRecoveryDialog.pageAccepted = text !== "";
				}

				onTextEdited: {
					passwordRecoveryDialog.codeRefusal = "";
				}
			}

			ButtonElementView {
				name: qsTr("Send the code again");
				text: qsTr("Send");
				description: passwordRecoveryDialog.secs === 0 ? "" : qsTr("A new code can be sent in %1 s").arg(passwordRecoveryDialog.secs);
				buttonEnabled: passwordRecoveryDialog.secs === 0;

				onClicked: {
					passwordRecoveryDialog.codeRefusal = "";
					sendEmailCodeRequestSender.send()
				}
			}

			Timer {
				interval: 1000;
				running: passwordRecoveryDialog.secs > 0;
				repeat: true;

				onTriggered: {
					if (passwordRecoveryDialog.secs > 0){
						passwordRecoveryDialog.secs--;
					}
				}
			}
		}
	}

	Component {
		id: passwordPageComp;

		PasswordInput {
			id: passwordInput;

			currentPasswordInputVisible: false;
			login: passwordRecoveryDialog.login;
			policy: passwordPolicyProvider;
			onAcceptedChanged: {
				passwordRecoveryDialog.pageAccepted = accepted;
			}
			onNewPasswordChanged: {
				passwordRecoveryDialog.newPassword = newPassword;
			}

			Connections {
				target: passwordRecoveryDialog;

				function onPasswordRefused(reason){
					passwordInput.refuseNewPassword(reason);
				}
			}
		}
	}

	GqlSdlRequestSender {
		permissionPath: passwordRecoveryDialog.permissionPath
		id: checkEmailRequestSender;
		gqlCommandId: ImtauthUsersSdlCommandIds.s_checkEmail;

		inputObjectComp: Component {
			CheckEmailInput {
				m_email: passwordRecoveryDialog.email;
			}
		}

		sdlObjectComp: Component {
			CheckEmailPayload {
				onFinished: {
					passwordRecoveryDialog.isWaiting = false;
					// The recovery goes on by the e-mail: the server does not tell whether it has an account
					if (m_success){
						passwordRecoveryDialog.login = passwordRecoveryDialog.email;
						sendEmailCodeRequestSender.send();
						passwordRecoveryDialog.openPage(2);
					}
					else if (m_message !== ""){
						PopupManager.addErrorMessage(m_message, true);
					}
				}
			}
		}

		onFinished: {
			if (status < 0){
				passwordRecoveryDialog.isWaiting = false;
			}
		}
	}

	GqlSdlRequestSender {
		permissionPath: passwordRecoveryDialog.permissionPath
		id: checkEmailCodeRequestSender;
		gqlCommandId: ImtauthUsersSdlCommandIds.s_checkEmailCode;

		inputObjectComp: Component {
			CheckEmailCodeInput {
				m_login: passwordRecoveryDialog.login;
				m_code: passwordRecoveryDialog.code;
			}
		}

		sdlObjectComp: Component {
			CheckEmailCodePayload {
				onFinished: {
					passwordRecoveryDialog.isWaiting = false;
					if (m_correctCode){
						passwordRecoveryDialog.openPage(3);
					}
					else{
						passwordRecoveryDialog.refuseCode();
					}
				}
			}
		}

		onFinished: {
			if (status < 0){
				passwordRecoveryDialog.isWaiting = false;
			}
		}
	}

	GqlSdlRequestSender {
		permissionPath: passwordRecoveryDialog.permissionPath
		id: sendEmailCodeRequestSender;
		gqlCommandId: ImtauthUsersSdlCommandIds.s_sendEmailCode;

		inputObjectComp: Component {
			SendEmailCodeInput {
				m_login: passwordRecoveryDialog.login;
			}
		}
		sdlObjectComp: Component {
			SendEmailCodePayload {
				onFinished: {
					if (m_success){
						passwordRecoveryDialog.secs = passwordRecoveryDialog.defaultSecs;
					}
					else{
						if (m_message !== ""){
							PopupManager.addErrorMessage(m_message, true);
						}
					}
				}
			}
		}
	}

	// Reached before any API client exists, so the policy is instantiated here.
	GqlBasedPasswordPolicyProvider {
		id: passwordPolicyProvider;
		permissionPath: passwordRecoveryDialog.permissionPath;
	}

	GqlSdlRequestSender {
		permissionPath: passwordRecoveryDialog.permissionPath
		id: changePasswordRequestSender;
		gqlCommandId: ImtauthUsersSdlCommandIds.s_changePassword;

		inputObjectComp: Component {
			ChangePasswordInput {
				m_login: passwordRecoveryDialog.login;
				m_newPassword: passwordRecoveryDialog.newPassword;
				m_verificationCode: passwordRecoveryDialog.code;
			}
		}

		sdlObjectComp: Component {
			ChangePasswordPayload {
				onFinished: {
					passwordRecoveryDialog.isWaiting = false;
					if (m_success){
						PopupManager.addSuccessMessage(qsTr("Password changed successfully"), true);
						passwordRecoveryDialog.passwordRecovered();
						passwordRecoveryDialog.finished(Enums.cancel)
					}
					// Without the old password the only credential is the code: it has expired meanwhile
					else if (m_violatedRules && m_violatedRules.length > 0 && m_violatedRules[0] === "InvalidCredentials"){
						passwordRecoveryDialog.refuseCode();
					}
					else{
						passwordRecoveryDialog.passwordRefused(passwordPolicyProvider.describeFailure(
									m_violatedRules,
									qsTr("Unable to change the password.")));
					}
				}
			}
		}

		onFinished: {
			if (status < 0){
				passwordRecoveryDialog.isWaiting = false;
			}
		}
	}
}
