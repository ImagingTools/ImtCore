// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.15
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtauthgui 1.0

/**
 * ProfileGeneralPage
 *
 * General tab of the ProfileView — editable name / email, and an inline password
 * change section (no separate modal). The avatar / username identity is already
 * shown once in the ProfileView banner above the page list, so it is not repeated
 * here.
 *
 * Editing does NOT write into the shared profile document as the user types —
 * only Save (via apiClient.setProfile) does. This keeps the ProfileView banner
 * showing the last-saved name, not whatever is currently typed but unsaved.
 *
 * Transport-free: all server operations go through the injected `apiClient`
 * (ProfileApiClient contract). The page owns its document as ViewBase.model.
 * `applyProfile()` is the single entry point that (re)populates it — called both
 * from this page's own apiClient subscription and, redundantly, by the
 * orchestrator (ProfileView) right after the fetch resolves, so the first-ever
 * load is not dependent on exactly one propagation path.
 */
ViewBase {
	id: generalPage

	anchors.fill: parent
	commandsPanelVisible: false
	contentColor: Style.baseColor

	property var apiClient: null
	readonly property var profileData: generalPage.model
	// The address the last code was sent to
	property string newMail: ""

	function applyProfile(profile) {
		if (!profile)
			return
		generalPage.model = profile
		generalPage.doUpdateGui()
	}

	Component.onCompleted: {
		if (generalPage.apiClient && generalPage.apiClient.lastProfile)
			generalPage.applyProfile(generalPage.apiClient.lastProfile)
	}

	Connections {
		target: generalPage.apiClient ? generalPage.apiClient : null
		function onProfileReceived(profile) {
			generalPage.applyProfile(profile)
		}
		function onProfileSaved() {
			banner.show(qsTr("Profile saved"), false)
		}
		function onProfileOperationFailed(message) {
			banner.show(message || qsTr("Unable to save the profile."), true)
		}
		function onEmailConfirmationRequired() {
			banner.show(qsTr("The e-mail changes when you enter the code sent to it"), false)
			ModalDialogManager.openDialog(emailCodeDialogComp, {})
		}
		// A mistyped code is entered again: it stays valid until it expires
		function onEmailChangeRefused(message) {
			ModalDialogManager.openDialog(emailCodeDialogComp, {"message": message})
		}
		function onEmailChangeConfirmed() {
			banner.show(qsTr("The new e-mail is confirmed"), false)
		}
	}

	Component {
		id: emailCodeDialogComp
		InputDialog {
			id: emailCodeDialog
			title: qsTr("Confirm your new e-mail")
			message: qsTr("Enter the code sent to %1. If no letter arrives, check the address.").arg(generalPage.newMail)
			placeHolderText: qsTr("Enter the code")
			onFinished: {
				if (buttonId == Enums.ok && generalPage.apiClient && generalPage.profileData) {
					generalPage.apiClient.confirmEmailChange(generalPage.profileData.m_id, emailCodeDialog.inputValue)
				}
			}
		}
	}

	// Populates the input fields from the last-loaded/last-saved document.
	// Deliberately one-way: typing into the fields never writes back here —
	// see the file header comment.
	function updateGui() {
		if (!generalPage.profileData)
			return
		nameInput.text = generalPage.profileData.m_name
		mailInput.text = generalPage.profileData.m_email
	}

	readonly property bool isChanged: generalPage.profileData
		? (nameInput.text !== generalPage.profileData.m_name || mailInput.text !== generalPage.profileData.m_email)
		: false
	// An account may have no e-mail: it does not keep its user from changing the name
	readonly property bool isMailAccepted: mailInput.acceptableInput || (generalPage.profileData ? mailInput.text === generalPage.profileData.m_email : false)
	readonly property bool canSave: generalPage.isChanged && nameInput.acceptableInput && generalPage.isMailAccepted

	function save() {
		if (!generalPage.canSave || !generalPage.apiClient)
			return
		generalPage.newMail = mailInput.text
		generalPage.apiClient.setProfile(generalPage.profileData.m_id, nameInput.text, mailInput.text)
	}

	ProfileNoticeBanner {
		id: banner
		anchors.top: parent.top
		anchors.left: parent.left
		anchors.right: parent.right
		anchors.margins: Style.marginXL
	}

	CustomScrollbar {
		id: scrollbar
		z: parent.z + 1
		anchors.right: parent.right
		anchors.top: flickable.top
		anchors.bottom: flickable.bottom
		secondSize: Style.marginM
		targetItem: flickable
	}

	Flickable {
		id: flickable
		anchors.top: banner.visible ? banner.bottom : parent.top
		anchors.left: parent.left
		anchors.right: parent.right
		anchors.bottom: parent.bottom
		anchors.margins: Style.marginXL
		anchors.topMargin: banner.visible ? Style.marginM : Style.marginXL
		// The content ends with this margin
		anchors.bottomMargin: 0
		contentWidth: width
		contentHeight: bodyColumn.height + Style.marginXL
		boundsBehavior: Flickable.StopAtBounds
		// The fields of the password are the last ones: their buttons may not stay below the edge
		onContentHeightChanged: {
			flickable.showPasswordFields()
		}
		onHeightChanged: {
			flickable.showPasswordFields()
		}

		function showPasswordFields() {
			if (passwordSection.editing)
				flickable.contentY = Math.max(0, flickable.contentHeight - flickable.height)
		}
		clip: true

		// Same layout as the document editors: a section title over a card of label | field rows.
		Column {
			id: bodyColumn
			anchors.horizontalCenter: parent.horizontalCenter
			width: Math.min(parent.width, Style.contentWidthMax)
			spacing: Style.marginM

			GroupHeaderView {
				width: parent.width
				title: qsTr("Account")
			}

			RegularExpressionValidator {
				id: notEmpty
				regularExpression: /^(?!\s*$).+/
			}

			RegularExpressionValidator {
				id: mailValid
				regularExpression: /\w+([-+.']\w+)*@\w+([-.]\w+)*\.\w+([-.]\w+)*/
			}

			GroupElementView {
				width: parent.width

				TextInputElementView {
					id: nameInput
					objectName: "NameInput"
					name: qsTr("Name")
					isRequired: true
					placeHolderText: qsTr("Enter the name")
					readOnly: generalPage.readOnly
					showErrorWhenInvalid: true
					errorText: qsTr("Please enter the name")
					textInputValidator: notEmpty
					onAccepted: {
						generalPage.save()
					}
				}

				TextInputElementView {
					id: mailInput
					objectName: "EmailInput"
					name: qsTr("Email Address")
					isRequired: true
					placeHolderText: qsTr("Enter the email")
					readOnly: generalPage.readOnly
					showErrorWhenInvalid: true
					deferErrorUntilEdited: true
					errorText: mailInput.text.trim() === "" ? qsTr("Please enter the email") : qsTr("Please enter a valid email address")
					textInputValidator: mailValid
					onAccepted: {
						generalPage.save()
					}
				}
			}

			Item {
				width: parent.width
				height: saveElementView.height

				Button {
					id: saveElementView
					anchors.right: parent.right
					text: qsTr("Save")
					variant: "primary"
					enabled: generalPage.canSave
					decorator: Component {
						ButtonDecorator {
							widthDefault: Style.buttonWidthXXL
						}
					}
					onClicked: {
						generalPage.save()
					}
				}
			}

			Column {
				id: signInSection

				width: bodyColumn.width
				spacing: Style.marginM
				visible: AuthorizationController.tenantsEnabled && signInSection.hasChoice
				property bool hasChoice: AuthorizationController.rememberedLoginOrganization() !== ""

				Item {
					width: parent.width
					height: Style.marginS
				}

				GroupHeaderView {
					width: signInSection.width
					title: qsTr("Space on sign-in")
				}

				GroupElementView {
					width: signInSection.width

					ElementView {
						name: qsTr("Remembered choice")
						description: qsTr("On this device you enter the space you chose without being asked")
						controlComp: Component {
							Button {
								objectName: "ResetLoginSpace"
								text: qsTr("Ask me on next sign-in")
								decorator: Component {
									ButtonDecorator {
										widthDefault: Style.buttonWidthXXL
									}
								}
								onClicked: {
									AuthorizationController.forgetLoginOrganization()
									signInSection.hasChoice = false
									banner.show(qsTr("You can choose a space next time you sign in."), false)
								}
							}
						}
					}
				}
			}

			// --- Security: password change, inline (no modal) ---
			Column {
				id: passwordSection
				width: parent.width
				spacing: Style.marginM
				visible: generalPage.profileData ? generalPage.profileData.m_systemId === "" : false

				readonly property bool needsCurrentPassword: !AuthorizationController.loggedUserIsSuperuser()

				// The new-password rows are shown while the user is changing the password.
				property bool editing: false

				// True while waiting for AuthorizationController's async result -
				// guards against reacting to an unrelated password-change signal
				// and against double-submitting while a request is in flight.
				property bool submitting: false

				readonly property bool isMismatch: confirmPasswordInput.text !== "" && newPasswordInput.text !== confirmPasswordInput.text

				// PasswordPolicyController instance, supplied by the injected transport.
				readonly property var policy: generalPage.apiClient ? generalPage.apiClient.passwordPolicy : null

				// Mirrors the server policy so the user is not sent to the server just to be rejected.
				function policyViolations() {
					if (!passwordSection.policy)
						return []

					let login = generalPage.profileData ? generalPage.profileData.m_username : ""
					return passwordSection.policy.validate(login, newPasswordInput.text)
				}

				function canSubmit() {
					return !passwordSection.submitting && (!passwordSection.policy || passwordSection.policy.loaded) && newPasswordInput.text !== "" && newPasswordInput.text === confirmPasswordInput.text
						&& (!needsCurrentPassword || currentPasswordInput.text !== "")
						&& passwordSection.policyViolations().length === 0
				}

				// apiClient is injected by binding, so the policy may appear after this page.
				onPolicyChanged: {
					if (passwordSection.policy)
						passwordSection.policy.load()
				}

				Component.onCompleted: {
					if (passwordSection.policy)
						passwordSection.policy.load()
				}

				function reset() {
					currentPasswordInput.text = ""
					newPasswordInput.text = ""
					confirmPasswordInput.text = ""
				}

				function startEditing() {
					passwordSection.reset()
					passwordSection.editing = true
					let firstInput = passwordSection.needsCurrentPassword ? currentPasswordInput : newPasswordInput
					firstInput.forceActiveFocus()
				}

				// The pressed button is hidden: the focus goes to the button that opened the fields
				function finishEditing() {
					passwordSection.reset()
					passwordSection.editing = false
					passwordElement.forceActiveFocus()
				}

				function submit() {
					if (!passwordSection.canSubmit())
						return
					passwordSection.submitting = true
					AuthorizationController.changePassword(generalPage.profileData.m_username, currentPasswordInput.text, newPasswordInput.text)
				}

				Connections {
					target: AuthorizationController
					function onChangePasswordSuccessfully() {
						if (!passwordSection.submitting)
							return
						passwordSection.submitting = false
						// AuthorizationController tells the success; a refusal shown before is over
						banner.hide()
						passwordSection.finishEditing()
					}
					function onChangePasswordFailed(message, violatedRules) {
						if (!passwordSection.submitting)
							return
						passwordSection.submitting = false

						let fallback = qsTr("Unable to change the password. Check your current password and try again.")
						let reason = passwordSection.policy
							? passwordSection.policy.describeFailure(violatedRules, fallback)
							: fallback
						if (currentPasswordInput.visible && violatedRules && violatedRules.indexOf("InvalidCredentials") >= 0) {
							currentPasswordInput.refusalText = reason
							currentPasswordInput.forceActiveFocus()
							return
						}

						banner.show(reason, true)
					}
				}

				Item {
					width: parent.width
					height: Style.marginS
				}

				GroupHeaderView {
					width: parent.width
					title: qsTr("Password")
				}

				GroupElementView {
					width: parent.width

					ElementView {
						id: passwordElement
						name: qsTr("Password")
						visible: !passwordSection.editing
						controlComp: Component {
							Button {
								text: qsTr("Change")
								decorator: Component {
									ButtonDecorator {
										widthDefault: Style.buttonWidthXXL
									}
								}
								onClicked: {
									passwordSection.startEditing()
								}
							}
						}
					}

					TextInputElementView {
						id: currentPasswordInput
						objectName: "CurrentPasswordInput"
						name: qsTr("Current password")
						visible: passwordSection.editing && passwordSection.needsCurrentPassword
						echoMode: TextInput.Password
						placeHolderText: qsTr("Enter your current password")
						onTextChanged: {
							currentPasswordInput.refusalText = ""
						}
						onAccepted: {
							passwordSection.submit()
						}
					}

					TextInputElementView {
						id: newPasswordInput
						objectName: "NewPasswordInput"
						name: qsTr("New password")
						visible: passwordSection.editing
						echoMode: TextInput.Password
						placeHolderText: qsTr("Enter a new password")
						bottomComp: Component {
							PasswordRequirementsView {
								width: parent.width
								policy: passwordSection.policy
								login: generalPage.profileData ? generalPage.profileData.m_username : ""
								password: newPasswordInput.text
							}
						}
						onAccepted: {
							passwordSection.submit()
						}
					}

					TextInputElementView {
						id: confirmPasswordInput
						objectName: "ConfirmPasswordInput"
						name: qsTr("Confirm new password")
						visible: passwordSection.editing
						echoMode: TextInput.Password
						placeHolderText: qsTr("Re-enter the new password")
						refusalText: passwordSection.isMismatch ? qsTr("Passwords don't match") : ""
						onAccepted: {
							passwordSection.submit()
						}
					}
				}

				Item {
					width: parent.width
					height: Math.max(changePasswordButton.height, cancelPasswordButton.height)
					visible: passwordSection.editing

					Button {
						id: changePasswordButton
						anchors.right: cancelPasswordButton.left
						anchors.rightMargin: Style.marginM
						text: passwordSection.submitting ? qsTr("Changing password…") : qsTr("Change Password")
						variant: "primary"
						enabled: passwordSection.canSubmit()
						decorator: Component {
							ButtonDecorator {
								widthDefault: Style.buttonWidthXXL
							}
						}
						onClicked: {
							passwordSection.submit()
						}
					}

					Button {
						id: cancelPasswordButton
						anchors.right: parent.right
						text: qsTr("Cancel")
						enabled: !passwordSection.submitting
						decorator: Component {
							ButtonDecorator {
								widthDefault: Style.buttonWidthXXL
							}
						}
						onClicked: {
							passwordSection.finishEditing()
						}
					}
				}
			}
		}
	}
}
