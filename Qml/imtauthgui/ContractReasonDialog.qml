// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtauthgui 1.0

/**
 * ContractReasonDialog
 *
 * A step of a contract that takes a reason: a refusal, a request of changes or a notice.
 * The notice says when the organization leaves: after the notice period or at once for a breach (showImmediate).
 * What the step does is said under the fields before it is done.
 *
 * The result is read in onFinished from contentItem: reason, isImmediate.
 */
Dialog {
	id: reasonDialog

	width: Math.max(Style.sizeHintM, Math.min(ModalDialogManager.activeView.width - 100, Style.sizeHintXL))

	property string message: ""
	// The message while the organization leaves at once
	property string immediateMessage: ""
	property string okText: qsTr("OK")
	// "primary", or "danger" for a step that cannot be taken back
	property string okVariant: "primary"
	property string reasonName: qsTr("Reason")
	property string reasonDescription: ""
	property bool isReasonRequired: true
	property bool showImmediate: false
	property string regularChoiceText: qsTr("After the notice period")

	// The parameters of openDialog are set after the dialog is created: it is set up when it starts
	onStarted: {
		addButton(Enums.ok, reasonDialog.okText, !reasonDialog.isReasonRequired, false, reasonDialog.okVariant)
		addButton(Enums.cancel, qsTr("Cancel"), true)
	}

	function __updateOk(content) {
		if (!reasonDialog.buttons)
			return
		var reasonGiven = content.reason !== "" || (!reasonDialog.isReasonRequired && !content.isImmediate)
		reasonDialog.buttons.setButtonState(Enums.ok, reasonGiven)
	}

	function __reasonDescription(isImmediate) {
		return isImmediate ? qsTr("Required when you leave at once") : reasonDialog.reasonDescription
	}

	function __message(isImmediate) {
		return isImmediate && reasonDialog.immediateMessage !== "" ? reasonDialog.immediateMessage : reasonDialog.message
	}

	contentComp: Component {
		Item {
			id: reasonContent

			width: reasonDialog.width
			height: reasonColumn.height + 2 * Style.marginXL

			readonly property string reason: reasonInput.text.trim()
			property bool isImmediate: false

			onReasonChanged: {
				reasonDialog.__updateOk(reasonContent)
			}

			onIsImmediateChanged: {
				reasonDialog.__updateOk(reasonContent)
			}

			Column {
				id: reasonColumn

				anchors.top: parent.top
				anchors.topMargin: Style.marginXL
				anchors.left: parent.left
				anchors.leftMargin: Style.marginXL
				anchors.right: parent.right
				anchors.rightMargin: Style.marginXL

				spacing: Style.marginL

				GroupElementView {
					width: parent.width

					ElementView {
						id: whenRow
						objectName: "NoticeWhen"
						name: qsTr("When to leave")
						visible: reasonDialog.showImmediate

						controlComp: Component {
							SegmentedButton {
								height: Style.controlHeightM
								isExclusive: true

								Button {
									objectName: "NoticeRegularChoice"
									checkable: true
									checked: !reasonContent.isImmediate
									text: reasonDialog.regularChoiceText
									widthFromDecorator: true
									heightFromDecorator: true
								}

								Button {
									objectName: "NoticeImmediateChoice"
									checkable: true
									checked: reasonContent.isImmediate
									text: qsTr("At once for a breach")
									widthFromDecorator: true
									heightFromDecorator: true
								}

								onClicked: {
									reasonContent.isImmediate = index === 1
								}
							}
						}
					}

					TextInputElementView {
						id: reasonInput
						objectName: "ReasonInput"
						// Leaving at once gives the breach as the reason
						isRequired: reasonDialog.isReasonRequired || reasonContent.isImmediate
						name: reasonDialog.reasonName
						description: reasonDialog.__reasonDescription(reasonContent.isImmediate)
						placeHolderText: reasonInput.isRequired ? qsTr("Required") : qsTr("Optional")
					}
				}

				InfoNoteView {
					objectName: "ReasonConsequence"
					width: parent.width
					text: reasonDialog.__message(reasonContent.isImmediate)
				}
			}
		}
	}
}
