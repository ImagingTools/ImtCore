// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtauthgui 1.0

/**
 * ContractSignDialog
 *
 * The signature of the user for the organization, with the position of the user.
 * The signature binds the organization to the revision of the terms the user sees: the dialog says so, names the
 * revision on its button and takes the signature only with the position.
 *
 * The result is read in onFinished from contentItem: position.
 */
Dialog {
	id: signDialog

	width: Math.max(Style.sizeHintM, Math.min(ModalDialogManager.activeView.width - 100, Style.sizeHintXL))

	property int revision: 0
	// For whom and by whom: shown when known
	property string tenantName: ""
	property string signerName: ""

	// The parameters of openDialog are set after the dialog is created: it is set up when it starts
	onStarted: {
		addButton(Enums.ok, signDialog.signButtonText(), false, false, "primary")
		addButton(Enums.cancel, qsTr("Cancel"), true)
	}

	function signButtonText() {
		return signDialog.revision > 0 ? qsTr("Sign revision %1").arg(signDialog.revision) : qsTr("Sign")
	}

	function explanation() {
		var whom = signDialog.tenantName !== ""
			? qsTr("You sign revision %1 on behalf of \"%2\".").arg(signDialog.revision).arg(signDialog.tenantName)
			: qsTr("You sign revision %1 for your organization.").arg(signDialog.revision)
		return whom + " " + qsTr("Once every party signs, the contract takes effect. If the terms change, the signature is asked again.")
	}

	contentComp: Component {
		Item {
			id: signContent

			width: signDialog.width
			height: signColumn.height + 2 * Style.marginXL

			readonly property string position: positionInput.text.trim()

			onPositionChanged: signDialog.setButtonEnabled(Enums.ok, signContent.position !== "")

			Column {
				id: signColumn

				anchors.top: parent.top
				anchors.topMargin: Style.marginXL
				anchors.left: parent.left
				anchors.leftMargin: Style.marginXL
				anchors.right: parent.right
				anchors.rightMargin: Style.marginXL

				spacing: Style.marginL

				InfoNoteView {
					objectName: "SignExplanation"
					width: parent.width
					text: signDialog.explanation()
				}

				NotBlankValidator {
					id: positionValidator
				}

				GroupElementView {
					width: parent.width

					TextElementView {
						name: qsTr("Signer")
						text: signDialog.signerName
						visible: signDialog.signerName !== ""
					}

					TextInputElementView {
						id: positionInput
						objectName: "SignPosition"
						name: qsTr("Position")
						isRequired: true
						showErrorWhenInvalid: true
						deferErrorUntilEdited: true
						errorText: qsTr("Enter your position")
						textInputValidator: positionValidator
						placeHolderText: qsTr("e.g. Director")
					}
				}
			}
		}
	}
}
