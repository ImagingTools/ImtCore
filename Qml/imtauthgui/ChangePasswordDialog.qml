import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0
import imtauthgui 1.0

// Changes the password of an account. Stays open until the server has accepted the new password and shows its refusal
// at the field.
Dialog {
	id: rootDialog;
	
	notClosingButtons: Enums.save;

	width: Math.max(Style.sizeHintL, Math.min(ModalDialogManager.activeView.width - 100, Style.sizeHintXXL));

	property bool currentPasswordInputVisible: true;
	property string login: "";
	property var policy: null;
	// An administrator sets the password of another user, which the policy may make temporary
	property bool isAssigned: false;
	// Proves the account when the user does not type the current password here, e.g. the expired one of the sign-in
	property string knownPassword: "";
	// The server has not answered yet
	property bool isWaiting: false;

	signal passwordChanged(string newPassword);

	function showRefusal(violatedRules){
		let fallback = qsTr("Unable to change the password.");
		let reason = rootDialog.policy ? rootDialog.policy.describeFailure(violatedRules, fallback) : fallback;
		if (violatedRules && violatedRules.indexOf("SecondFactorRequired") >= 0){
			rootDialog.contentItem.input.askForMfaCode("");
		}
		else if (violatedRules && violatedRules.indexOf("SecondFactorInvalid") >= 0){
			rootDialog.contentItem.input.askForMfaCode(reason);
		}
		else if (rootDialog.currentPasswordInputVisible && violatedRules && violatedRules.indexOf("AccountLocked") >= 0){
			rootDialog.contentItem.input.refuseCurrentPassword(reason);
		}
		else if (!violatedRules || violatedRules.indexOf("InvalidCredentials") < 0){
			rootDialog.contentItem.input.refuseNewPassword(reason);
		}
		else if (rootDialog.currentPasswordInputVisible){
			rootDialog.contentItem.input.refuseCurrentPassword(reason);
		}
		else if (AuthorizationController.loggedUserIsSuperuser()){
			rootDialog.contentItem.input.refuseNewPassword(qsTr("This server may not reset the password. Reset it on the server that manages the accounts."));
		}
		else{
			rootDialog.contentItem.input.refuseNewPassword(reason);
		}
	}

	onFinished: {
		if (buttonId !== Enums.save || rootDialog.isWaiting){
			return;
		}

		rootDialog.isWaiting = true;
		AuthorizationController.changePassword(
					rootDialog.login,
					rootDialog.currentPasswordInputVisible ? rootDialog.contentItem.oldPassword : rootDialog.knownPassword,
					rootDialog.contentItem.newPassword,
					rootDialog.contentItem.mfaCode);
	}

	Connections {
		target: AuthorizationController;
		enabled: rootDialog.isWaiting;

		function onChangePasswordSuccessfully(){
			rootDialog.isWaiting = false;
			rootDialog.passwordChanged(rootDialog.contentItem.newPassword);
			rootDialog.finished(Enums.ok);
		}

		function onChangePasswordFailed(message, violatedRules){
			rootDialog.isWaiting = false;
			rootDialog.showRefusal(violatedRules);
		}
	}

	Component.onCompleted: {
		addButton(Enums.save, qsTr("Change Password"), false)
		addButton(Enums.cancel, qsTr("Cancel"), true)
	}
	
	Keys.onPressed: {
		if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter) && rootDialog.buttonIsEnabled(Enums.save)){
			event.accepted = true;
			rootDialog.finished(Enums.save);
		}
	}
	
	contentComp: Component {
		Item {
			width: rootDialog.width;
			height: column.height + 2 *  Style.marginXL;
			
			property alias oldPassword: column.oldPassword;
			property alias newPassword: column.newPassword;
			property alias mfaCode: column.mfaCode;
			property alias input: column;
			
			PasswordInput {
				id: column;
				
				anchors.verticalCenter: parent.verticalCenter;
				anchors.left: parent.left;
				anchors.leftMargin: Style.marginXL;
				anchors.right: parent.right;
				anchors.rightMargin: Style.marginXL;
				currentPasswordInputVisible: rootDialog.currentPasswordInputVisible;
				login: rootDialog.login;
				policy: rootDialog.policy;
				hint: rootDialog.isAssigned && rootDialog.policy ? rootDialog.policy.describeAssignedPassword() : "";

				onAcceptedChanged: {
					rootDialog.setButtonEnabled(Enums.save, accepted);
				}
			}

			Loading {
				anchors.fill: parent;
				visible: rootDialog.isWaiting;
				background.opacity: 0;
			}
		}
	}
}


