// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0

// Setup of the second factor: the secret goes into an authenticator app, a code of the app confirms it,
// then the recovery codes are shown once.
Dialog {
	id: rootDialog;
	objectName: "MfaEnrollmentDialog"

	width: Math.max(Style.sizeHintL, Math.min(ModalDialogManager.activeView.width - 100, Style.sizeHintXXL));
	title: qsTr("Set up two-factor authentication");
	notClosingButtons: Enums.apply;

	property string login: "";
	property string password: "";

	// Setup service of the second factor (MfaApiClient)
	property MfaApiClient apiClient: null;

	property string secret: "";
	property string otpAuthUri: "";
	property string recoveryCodesText: "";
	property bool isCompleted: false;

	Component.onCompleted: {
		addButton(Enums.apply, qsTr("Confirm"), false);
		addButton(Enums.close, qsTr("Close"), true);

		if (rootDialog.apiClient){
			rootDialog.apiClient.beginEnrollment(rootDialog.login, rootDialog.password);
		}
		else{
			PopupManager.addErrorMessage(qsTr("Two-factor authentication cannot be set up in this application"), true);
		}
	}

	Connections {
		target: rootDialog.apiClient;

		function onEnrollmentStarted(secret, otpAuthUri){
			rootDialog.secret = secret;
			rootDialog.otpAuthUri = otpAuthUri;
		}

		function onEnrollmentCompleted(recoveryCodes){
			rootDialog.recoveryCodesText = recoveryCodes.join("\n");
			rootDialog.isCompleted = true;
			rootDialog.password = "";
			rootDialog.buttons.setButtonState(Enums.apply, false);
		}

		function onOperationFailed(message){
			let errorText = message !== "" ? message : qsTr("Two-factor authentication could not be set up");
			PopupManager.addErrorMessage(errorText, true);
			if (rootDialog.secret !== ""){
				rootDialog.buttons.setButtonState(Enums.apply, true);
			}
		}
	}

	onFinished: {
		if (buttonId === Enums.apply && rootDialog.contentItem && rootDialog.apiClient){
			rootDialog.buttons.setButtonState(Enums.apply, false);
			rootDialog.apiClient.completeEnrollment(rootDialog.login, rootDialog.password, rootDialog.contentItem.code);
		}
	}

	contentComp: Component {
		Item {
			width: rootDialog.width;
			height: column.height + 2 * Style.marginXL;

			property alias code: codeInput.text;

			Column {
				id: column;

				anchors.verticalCenter: parent.verticalCenter;
				anchors.left: parent.left;
				anchors.leftMargin: Style.marginXL;
				anchors.right: parent.right;
				anchors.rightMargin: Style.marginXL;

				spacing: Style.marginM;

				Text {
					width: parent.width;
					visible: !rootDialog.isCompleted;

					color: Style.textColor;
					font.family: Style.fontFamily;
					font.pixelSize: Style.fontSizeM;
					wrapMode: Text.WordWrap;

					text: qsTr("Add this account to an authenticator app (for example Microsoft Authenticator, Google Authenticator or FreeOTP) with the key below, then enter the 6-digit code the app shows.");
				}

				Text {
					visible: !rootDialog.isCompleted;

					color: Style.textColor;
					font.family: Style.fontFamilyBold;
					font.pixelSize: Style.fontSizeM;

					text: qsTr("Key");
				}

				CustomTextField {
					id: secretInput;
					objectName: "MfaSecretInput"

					width: parent.width;
					height: Style.controlHeightM;
					visible: !rootDialog.isCompleted;

					readOnly: true;
					text: rootDialog.secret;
				}

				Text {
					visible: !rootDialog.isCompleted;

					color: Style.textColor;
					font.family: Style.fontFamilyBold;
					font.pixelSize: Style.fontSizeM;

					text: qsTr("Link for the app");
				}

				CustomTextField {
					id: uriInput;
					objectName: "MfaUriInput"

					width: parent.width;
					height: Style.controlHeightM;
					visible: !rootDialog.isCompleted;

					readOnly: true;
					text: rootDialog.otpAuthUri;
				}

				Text {
					visible: !rootDialog.isCompleted;

					color: Style.textColor;
					font.family: Style.fontFamilyBold;
					font.pixelSize: Style.fontSizeM;

					text: qsTr("Code from the app");
				}

				CustomTextField {
					id: codeInput;
					objectName: "MfaEnrollmentCodeInput"

					width: parent.width;
					height: Style.controlHeightM;
					visible: !rootDialog.isCompleted;

					placeHolderText: qsTr("6-digit code");

					onTextChanged: {
						if (rootDialog.buttons){
							rootDialog.buttons.setButtonState(Enums.apply, rootDialog.secret !== "" && codeInput.text.length >= 6);
						}
					}

					onAccepted: {
						if (rootDialog.buttons && rootDialog.buttons.getButtonState(Enums.apply)){
							rootDialog.finished(Enums.apply);
						}
					}
				}

				Text {
					width: parent.width;
					visible: rootDialog.isCompleted;

					color: Style.textColor;
					font.family: Style.fontFamily;
					font.pixelSize: Style.fontSizeM;
					wrapMode: Text.WordWrap;

					text: qsTr("Two-factor authentication is set up. Keep these recovery codes in a safe place: each of them signs you in once if you lose your phone. They are not shown again.");
				}

				TextEdit {
					id: recoveryCodesEdit;
					objectName: "MfaRecoveryCodes"

					width: parent.width;
					visible: rootDialog.isCompleted;

					readOnly: true;
					selectByMouse: true;
					color: Style.textColor;
					font.family: "Courier";
					font.pixelSize: Style.fontSizeM;

					text: rootDialog.recoveryCodesText;
				}
			}
		}
	}
}
