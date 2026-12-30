import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtguigql 1.0
import imtauthgui 1.0
import imtcontrols 1.0
import imtauthUsersSdl 1.0

Rectangle {
	id: root;
	property string permissionPath: ""
	objectName: "SuperuserPasswordPage"

	anchors.fill: parent;
	color: "transparent";

	property bool isSubmitting: false;
	property string errorMessage: "";
	// The server accepts the account only with the token it wrote to a file on its machine
	property bool setupTokenRequired: ApplicationInfoProvider.setupTokenRequired;

	signal passwordSetted();

	UserData {
		id: userDataModel;
		m_username: "su";
		m_name: "superuser";
	}

	// Reached before any API client exists, so the policy is instantiated here.
	GqlBasedPasswordPolicyProvider {
		id: passwordPolicyProvider;
		permissionPath: root.permissionPath;
	}

	Component.onCompleted: {
		userGeneralEditor.mailInput.forceActiveFocus();
	}

	// Tab can move the focus to a field outside the visible part of a small window: the form scrolls it into view
	function ensureFieldVisible(field){
		let fieldTop = field.mapToItem(setupContainer, 0, 0).y;
		let fieldBottom = fieldTop + field.height;
		if (fieldTop < setupViewport.contentY){
			setupViewport.contentY = Math.max(0, fieldTop - Style.marginM);
		}
		else if (fieldBottom > setupViewport.contentY + setupViewport.height){
			setupViewport.contentY = Math.max(0, Math.min(setupViewport.contentHeight - setupViewport.height, fieldBottom - setupViewport.height + Style.marginM));
		}
	}

	Connections {
		target: setupTokenInput.controlItem;

		function onActiveFocusChanged(){
			if (setupTokenInput.controlItem.activeFocus){
				root.ensureFieldVisible(setupTokenInput);
			}
		}
	}

	Connections {
		target: userGeneralEditor.nameInput.controlItem;

		function onActiveFocusChanged(){
			if (userGeneralEditor.nameInput.controlItem.activeFocus){
				root.ensureFieldVisible(userGeneralEditor.nameInput);
			}
		}
	}

	Connections {
		target: userGeneralEditor.mailInput.controlItem;

		function onActiveFocusChanged(){
			if (userGeneralEditor.mailInput.controlItem.activeFocus){
				root.ensureFieldVisible(userGeneralEditor.mailInput);
			}
		}
	}

	Connections {
		target: userGeneralEditor.passwordInput.controlItem;

		function onActiveFocusChanged(){
			if (userGeneralEditor.passwordInput.controlItem.activeFocus){
				root.ensureFieldVisible(userGeneralEditor.passwordInput);
			}
		}
	}

	Connections {
		target: userGeneralEditor.confirmPasswordInput.controlItem;

		function onActiveFocusChanged(){
			if (userGeneralEditor.confirmPasswordInput.controlItem.activeFocus){
				root.ensureFieldVisible(userGeneralEditor.confirmPasswordInput);
			}
		}
	}

	function setSuperuserPassword(){
		root.errorMessage = "";
		root.isSubmitting = true;
		createSuperuserRequest.send();
	}

	GqlSdlRequestSender {
		permissionPath: root.permissionPath
		id: createSuperuserRequest;
		requestType: 1; // Mutation
		gqlCommandId: ImtauthUsersSdlCommandIds.s_createSuperuser;

		inputObjectComp: Component {
			CreateSuperuserInput {
				m_password: userGeneralEditor.passwordInput.text;
				m_mail: userGeneralEditor.mailInput.text;
				m_name: userGeneralEditor.nameInput.text;
				m_setupToken: setupTokenInput.text.trim();
			}
		}

		sdlObjectComp: Component {
			CreateSuperuserPayload {
				onFinished: {
					root.isSubmitting = false;

					if (m_success){
						root.passwordSetted();
					}
					else{
						root.errorMessage = m_message || qsTr("Unable to create the administrator account");
					}
				}
			}
		}

		// Without this, a transport-level failure (network drop, 500, timeout) left
		// isSubmitting stuck true forever - no error, no way to retry, since nothing
		// ever cleared it (this is what used to hang behind a permanent full-screen
		// loading overlay before this page managed its own loading/error state).
		function onError(message, type){
			root.isSubmitting = false;
			root.errorMessage = message || qsTr("Unable to reach server");
		}
	}

	// Dimmed backdrop + centered card, same language as AuthorizationPage - this is
	// the other half of the same first-run flow (setup, then sign in).
	Rectangle {
		anchors.fill: parent;
		color: Style.overlayBackgroundColor;
		opacity: 0.5;
	}

	MouseArea {
		anchors.fill: parent;

		onClicked: {}
	}

	// Shows that the form goes on below the window, e.g. to the setup token or the button
	CustomScrollbar {
		id: setupScrollbar;

		z: setupViewport.z + 1;
		anchors.right: setupViewport.right;
		anchors.top: setupViewport.top;
		anchors.bottom: setupViewport.bottom;
		secondSize: Style.marginM;
		targetItem: setupViewport;
	}

	Flickable {
		id: setupViewport;

		anchors.centerIn: root;
		width: Math.min(Style.sizeHintXXL, root.width);
		height: Math.min(setupContainer.height, root.height);
		contentWidth: setupViewport.width;
		contentHeight: setupContainer.height;
		flickableDirection: Flickable.VerticalFlick;
		boundsBehavior: Flickable.StopAtBounds;
		clip: true;

		Rectangle {
			id: setupContainer;

			width: setupViewport.width;
			height: heroItem.height + Style.marginL + bodyColumn.height;

			radius: Style.radiusL;
			color: Style.baseColor;
			border.width: 1;
			border.color: Style.borderColor;

			clip: true;

			// Hero: an icon badge + purpose-built heading instead of the login page's
			// generic "Welcome to X" - this only ever appears once, on a fresh server
			// with no administrator yet, so it should read as a distinct, deliberate
			// setup step rather than a reskinned login form. AdminPanel is one of the
			// icon set's existing template icons (see Include/imtgui/Resources/Icons/
			// Template), same family as the Error/Alert/Ok icons already used by
			// PopupManager - not a one-off addition.
			Item {
				id: heroItem;

				width: parent.width;
				height: heroColumn.height + Style.marginXL + Style.marginL;

				Column {
					id: heroColumn;

					anchors.top: parent.top;
					anchors.topMargin: Style.marginXL;
					anchors.horizontalCenter: parent.horizontalCenter;

					width: parent.width - 2 * Style.marginXL;
					spacing: Style.marginM;

					Item {
						id: iconBadgeItem;
						width: parent.width;
						height: Style.iconSizeXXL;

						Rectangle {
							id: iconBadge;
							anchors.horizontalCenter: parent.horizontalCenter;
							width: Style.iconSizeXXL;
							height: Style.iconSizeXXL;
							radius: width / 2;
							color: Style.imagingToolsAccentColor;
							opacity: Style.popupIconChipOpacity;
						}

						Image {
							anchors.centerIn: iconBadge;
							width: Style.iconSizeL;
							height: width;
							sourceSize.width: width;
							sourceSize.height: height;
							source: "../../../" + Style.getIconPath("Icons/AdminPanel", Icon.State.On, Icon.Mode.Normal);
						}
					}

					Text {
						width: parent.width;

						color: Style.titleColor;
						font.family: Style.fontFamilyBold;
						font.pixelSize: Style.fontSizeXXL;

						horizontalAlignment: Text.AlignHCenter;
						wrapMode: Text.Wrap;

						text: qsTr("Create the administrator account");
					}

					Text {
						width: parent.width;

						color: Style.subtitleColor;
						font.family: Style.fontFamily;
						font.pixelSize: Style.fontSizeM;

						horizontalAlignment: Text.AlignHCenter;
						wrapMode: Text.Wrap;

						text: qsTr("This server doesn't have one yet. Set a name and password below - you'll sign in with them right after.");
					}
				}

				Rectangle {
					anchors.left: parent.left;
					anchors.right: parent.right;
					anchors.bottom: parent.bottom;
					height: 1;
					color: Style.borderColor;
				}
			}

			Column {
				id: bodyColumn;

				anchors.top: heroItem.bottom;
				anchors.topMargin: Style.marginL;
				anchors.horizontalCenter: parent.horizontalCenter;

				spacing: Style.marginL;
				width: setupContainer.width - 2 * Style.marginXL;

				TextInputElementView {
					id: setupTokenInput;

					objectName: "SetupTokenInput";

					visible: root.setupTokenRequired;
					width: parent.width;

					name: qsTr("Setup token");
					description: qsTr("The server wrote the setup token to a file on its machine. The log of the server names the file.");
					isRequired: true;
					placeHolderText: qsTr("Enter the setup token");
					readOnly: root.isSubmitting;
					showErrorWhenInvalid: false;
				}

				UserGeneralEditor {
					id: userGeneralEditor;
					width: parent.width;
					userData: userDataModel;
					passwordPolicy: passwordPolicyProvider;
					canHideGroup: false;
					readOnly: root.isSubmitting;
					usernameInput.readOnly: true;

					// Per-field inline validation text (TextInputElementView.showErrorWhenInvalid)
					// fires on every keystroke - live email regex, in particular - and resizes
					// its field immediately, which made the whole card (and the button below it)
					// visibly jump while typing. The Create button is already disabled until the
					// form is valid, so per-keystroke error text isn't pulling its weight here.
					usernameInput.showErrorWhenInvalid: false;
					nameInput.showErrorWhenInvalid: false;
					mailInput.showErrorWhenInvalid: false;
					passwordInput.showErrorWhenInvalid: false;
					confirmPasswordInput.showErrorWhenInvalid: false;

					// Without the inline errors the required fields are marked up front instead.
					mailInput.isRequired: true;
					passwordInput.isRequired: true;
					confirmPasswordInput.isRequired: true;

					onEmitUpdateModel: {
						updateModel();
					}

					onUserDataChanged: {
						updateGui();
					}
				}

				// Same accent-rail + icon-chip banner language as the app's popup error
				// messages (see PopupContainer.qml / Style.popupError*) - so a failed
				// attempt reads as "the same kind of error you always see here", not a
				// one-off. Sits right below the (still filled-in) form so nothing needs
				// retyping.
				Rectangle {
					id: errorBanner;

					visible: root.errorMessage !== "";
					width: parent.width;
					height: errorRow.height + 2 * Style.marginM;

					radius: Style.radiusM;
					color: Style.popupErrorBackgroundColor;
					border.width: 1;
					border.color: Style.borderColor;
					clip: true;

					Rectangle {
						id: errorAccentRail;
						anchors.left: parent.left;
						anchors.top: parent.top;
						anchors.bottom: parent.bottom;
						width: Style.spacingXS;
						color: Style.popupErrorAccentColor;
					}

					Row {
						id: errorRow;

						anchors.left: parent.left;
						anchors.right: parent.right;
						anchors.verticalCenter: parent.verticalCenter;
						anchors.leftMargin: Style.marginM + errorAccentRail.width;
						anchors.rightMargin: Style.marginM;
						spacing: Style.marginS;

						Image {
							width: Style.iconSizeM;
							height: width;
							anchors.verticalCenter: parent.verticalCenter;
							sourceSize.width: width;
							sourceSize.height: height;
							source: "../../../" + Style.getIconPath("Icons/Error", Icon.State.On, Icon.Mode.Normal);
						}

						Text {
							width: errorRow.width - Style.iconSizeM - errorRow.spacing;

							text: root.errorMessage;
							color: Style.errorTextColor;
							font.family: Style.fontFamily;
							font.pixelSize: Style.fontSizeM;
							wrapMode: Text.Wrap;
						}
					}
				}

				Item {
					width: parent.width;
					height: buttonContent.height + Style.marginL;

					Column {
						id: buttonContent;
						anchors.centerIn: parent;
						spacing: Style.marginM;
						width: parent.width;

						Button {
							id: okButton;
							anchors.horizontalCenter: parent.horizontalCenter;

							enabled: !root.isSubmitting &&
									 (!root.setupTokenRequired || setupTokenInput.text.trim() !== "") &&
									 userGeneralEditor.mailInput.acceptableInput &&
									 userGeneralEditor.passwordAccepted();

							text: qsTr("Create account");

							onActiveFocusChanged: {
								if (okButton.activeFocus){
									root.ensureFieldVisible(okButton);
								}
							}

							onClicked: {
								root.setSuperuserPassword();
							}

							Loading {
								visible: root.isSubmitting;
								anchors.right: parent.right;
								anchors.rightMargin: Style.marginS;
								anchors.verticalCenter: parent.verticalCenter;
								width: Style.iconSizeS;
								height: Style.iconSizeS;
								color: "transparent";
								background.color: "transparent";
								indicatorSize: Style.iconSizeXS;
								z: 20;
							}
						}
					}
				}

				// Bottom breathing room, matching AuthorizationPage's card.
				Item {
					width: 1;
					height: Style.marginM;
				}
			}
		}
	}
}
