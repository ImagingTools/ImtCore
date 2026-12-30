// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0

// Setup of the second factor: the secret goes into an authenticator app, a code of the app confirms it,
// then the recovery codes are shown once.
Dialog {
	id: rootDialog;
	objectName: "MfaEnrollmentDialog"

	width: Math.max(Style.sizeHintL, Math.min(ModalDialogManager.activeView.width - 2 * Style.marginXXL, Style.sizeHintXXL));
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

	// Why the setup could not be started
	property string startError: "";
	// The server has not answered yet
	property bool isWaiting: false;

	readonly property bool isCodePage: rootDialog.secret !== "" && !rootDialog.isCompleted;

	function updateButton(){
		rootDialog.setButtonEnabled(Enums.apply, rootDialog.isCodePage && !rootDialog.isWaiting && rootDialog.contentItem.code.trim().length >= 6);
	}

	onIsWaitingChanged: {
		rootDialog.updateButton();
	}

	Component.onCompleted: {
		addButton(Enums.apply, qsTr("Confirm"), false);
		addButton(Enums.close, qsTr("Close"), true);
	}

	// Not at the completion of the dialog: login, password and service are set after it
	onStarted: {
		if (!rootDialog.apiClient){
			rootDialog.startError = qsTr("Two-factor authentication cannot be set up in this application");
			return;
		}

		rootDialog.isWaiting = true;
		rootDialog.apiClient.beginEnrollment(rootDialog.login, rootDialog.password);
	}

	Connections {
		target: rootDialog.apiClient;

		function onEnrollmentStarted(secret, otpAuthUri){
			rootDialog.secret = secret;
			rootDialog.otpAuthUri = otpAuthUri;
			rootDialog.isWaiting = false;
			rootDialog.contentItem.focusCode();
		}

		function onEnrollmentCompleted(recoveryCodes){
			rootDialog.recoveryCodesText = recoveryCodes.join("\n");
			rootDialog.isCompleted = true;
			rootDialog.password = "";
			rootDialog.isWaiting = false;
			rootDialog.removeButton(Enums.apply);
			rootDialog.setButtonName(Enums.close, qsTr("Continue to sign in"));
			rootDialog.contentItem.focusCopyButton();
		}

		function onOperationFailed(message){
			let reason = message !== "" ? message : qsTr("Two-factor authentication could not be set up");
			rootDialog.isWaiting = false;
			if (rootDialog.isCodePage){
				rootDialog.contentItem.refuseCode(reason);
			}
			else{
				rootDialog.startError = reason;
			}
		}
	}

	onFinished: {
		if (buttonId === Enums.apply && rootDialog.isCodePage && !rootDialog.isWaiting){
			rootDialog.isWaiting = true;
			rootDialog.apiClient.completeEnrollment(rootDialog.login, rootDialog.password, rootDialog.contentItem.code.trim());
		}
	}

	contentComp: Component {
		Item {
			id: content;

			width: rootDialog.width;
			height: column.height + 2 * Style.marginXL;

			property alias code: codeInput.text;

			function focusCode(){
				codeInput.forceActiveFocus();
			}

			function focusCopyButton(){
				copyCodesButton.forceActiveFocus();
			}

			function refuseCode(reason){
				codeInput.refusalText = reason;
				codeInput.forceActiveFocus();
			}

			Column {
				id: column;

				anchors.verticalCenter: parent.verticalCenter;
				anchors.left: parent.left;
				anchors.leftMargin: Style.marginXL;
				anchors.right: parent.right;
				anchors.rightMargin: Style.marginXL;

				spacing: Style.marginXL;

				BaseText {
					objectName: "MfaStartError";
					width: parent.width;
					visible: rootDialog.startError !== "";
					wrapMode: Text.WordWrap;
					color: Style.errorTextColor;
					text: rootDialog.startError;
				}

				BaseText {
					width: parent.width;
					visible: rootDialog.startError === "" && !rootDialog.isCompleted;
					wrapMode: Text.WordWrap;
					text: qsTr("Add this account to an authenticator app (for example Microsoft Authenticator, Google Authenticator or FreeOTP) with the key below, then enter the 6-digit code the app shows.");
				}

				GroupElementView {
					width: parent.width;
					visible: rootDialog.startError === "" && !rootDialog.isCompleted;

					CopyTextElementView {
						objectName: "MfaSecretInput"
						name: qsTr("Key");
						// Easier to type on a phone, and the field may be too narrow for the whole key
						description: rootDialog.secret.replace(/(.{4})(?=.)/g, "$1 ");
						text: rootDialog.secret;
						copyToolTip: qsTr("Copy the key");
					}

					CopyTextElementView {
						objectName: "MfaUriInput"
						name: qsTr("Link for the app");
						text: rootDialog.otpAuthUri;
						copyToolTip: qsTr("Copy the link");
					}

					TextInputElementView {
						id: codeInput;
						objectName: "MfaEnrollmentCodeInput"
						name: qsTr("Code from the app");
						placeHolderText: qsTr("6-digit code");
						readOnly: rootDialog.secret === "";

						onTextEdited: {
							codeInput.refusalText = "";
						}

						onTextChanged: {
							rootDialog.updateButton();
						}

						onAccepted: {
							if (rootDialog.buttonIsEnabled(Enums.apply)){
								rootDialog.finished(Enums.apply);
							}
						}
					}
				}

				BaseText {
					width: parent.width;
					visible: rootDialog.isCompleted;
					wrapMode: Text.WordWrap;
					text: qsTr("Two-factor authentication is set up. Keep these recovery codes in a safe place: each of them signs you in once if you lose your phone. They are not shown again. To sign in now, wait for the next code of the app.");
				}

				Item {
					width: parent.width;
					height: recoveryCodesEdit.height;
					visible: rootDialog.isCompleted;

					TextEdit {
						id: recoveryCodesEdit;
						objectName: "MfaRecoveryCodes"

						anchors.left: parent.left;
						anchors.right: copyCodesButton.left;
						anchors.rightMargin: Style.marginM;

						readOnly: true;
						selectByMouse: true;
						color: Style.textColor;
						font.family: "Courier";
						font.pixelSize: Style.fontSizeM;

						text: rootDialog.recoveryCodesText;
					}

					Button {
						id: copyCodesButton;
						objectName: "CopyRecoveryCodesButton";

						property bool copied: false;

						anchors.top: parent.top;
						anchors.right: parent.right;
						width: Style.buttonWidthXXL;
						height: Style.controlHeightM;
						text: copyCodesButton.copied ? qsTr("Copied") : qsTr("Copy");

						onClicked: {
							recoveryCodesEdit.selectAll();
							recoveryCodesEdit.copy();
							copyCodesButton.copied = true;
						}
					}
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
