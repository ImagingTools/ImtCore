// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.15
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtcolgui 1.0
import imtauthgui 1.0

/**
 * AddPartnerDialog
 *
 * One dialog for the three ways to a partner, as tabs: by the code the partner gave, by an organization found in the
 * directory, and a user invited by its login or e-mail. The message goes with each of them. The tab Code needs
 * canUseCode (connection codes on), the tab Directory directoryDataProvider, the tab User canInviteUsers; a tab without
 * it is not shown.
 *
 * The result is read in onFinished(Enums.ok) from contentItem: kind ("Code", "Directory" or "User"), code,
 * targetTenantId, targetTenantName, identifier and message.
 */
Dialog {
	id: addDialog

	width: Math.max(Style.sizeHintM, Math.min(ModalDialogManager.activeView ? ModalDialogManager.activeView.width - 100 : Style.sizeHintXL, Style.sizeHintXL))
	title: qsTr("Add partner")

	// The search of the directory (FilterableSelectDataProvider); null shows no tab Directory
	property var directoryDataProvider: null
	property bool canInviteUsers: false
	// Connection codes are on: the tab Code is shown
	property bool canUseCode: true
	// A refused request is written again: what was typed is offered
	property string initialCode: ""
	property string initialMessage: ""

	// The parameters of openDialog are set after the dialog is created: it is set up when it starts
	onStarted: {
		addButton(Enums.ok, qsTr("Send request"), false, false, "primary")
		addButton(Enums.cancel, qsTr("Cancel"), true)
		if (addDialog.contentItem) {
			addDialog.contentItem.setMessage(addDialog.initialMessage)
			addDialog.contentItem.updatePages()
		}
	}

	// The button names what it sends and is enabled once the tab has what it needs
	function updateButton(kind, isComplete) {
		addDialog.setButtonName(Enums.ok, kind === "User" ? qsTr("Send invitation") : qsTr("Send request"))
		if (addDialog.buttons)
			addDialog.buttons.setButtonState(Enums.ok, isComplete)
	}

	contentComp: Component {
		Item {
			id: addContent

			width: addDialog.width
			height: addColumn.height + 2 * Style.marginXL

			readonly property string kind: tabs.currentIndex >= 0 && tabs.currentIndex < tabs.pagesModel.count ? tabs.pagesModel.get(tabs.currentIndex).id : "Code"
			property string code: ""
			property string targetTenantId: ""
			property string targetTenantName: ""
			property string identifier: ""
			readonly property string message: messageInput.text.trim()
			readonly property bool isComplete: addContent.isCompleteFor(addContent.kind, addContent.code, addContent.targetTenantId, addContent.identifier)

			function isCompleteFor(kind, code, targetTenantId, identifier) {
				if (kind === "Directory")
					return targetTenantId !== ""
				if (kind === "User")
					return identifier !== ""
				return code !== ""
			}

			onKindChanged: addDialog.updateButton(addContent.kind, addContent.isComplete)
			onIsCompleteChanged: addDialog.updateButton(addContent.kind, addContent.isComplete)

			function setMessage(text) {
				messageInput.text = text
			}

			function updatePages() {
				tabs.clear()
				if (addDialog.canUseCode)
					tabs.addPage("Code", qsTr("By code"), codePageComp, "")
				if (addDialog.directoryDataProvider)
					tabs.addPage("Directory", qsTr("In the directory"), directoryPageComp, "")
				if (addDialog.canInviteUsers)
					tabs.addPage("User", qsTr("User"), userPageComp, "")
				tabs.activatePage(0)
				addDialog.updateButton(addContent.kind, addContent.isComplete)
			}

			Column {
				id: addColumn

				anchors.top: parent.top
				anchors.topMargin: Style.marginL
				anchors.left: parent.left
				anchors.leftMargin: Style.marginXL
				anchors.right: parent.right
				anchors.rightMargin: Style.marginXL

				spacing: Style.marginL

				MultiPageView {
					id: tabs

					objectName: "AddPartnerTabs"
					width: parent.width
					height: Style.controlHeightM + Style.marginS + Style.sizeHintBXS + Style.marginXL
					mainMargin: 0
					tabsOnTop: true
				}

				GroupElementView {
					width: parent.width

					TextInputElementView {
						id: messageInput

						objectName: "AddPartnerMessage"
						name: addContent.kind === "User" ? qsTr("Message to the user") : qsTr("Message to the partner")
						placeHolderText: qsTr("Optional")
					}
				}

				BaseText {
					width: parent.width
					wrapMode: Text.WordWrap
					text: addContent.kind === "User"
						  ? qsTr("The user gets the invitation among its organizations. You will not learn whether a user has this login or e-mail until it accepts.")
						  : qsTr("Once the partner accepts, the organizations are in each other's address book. The roles, the terms and the access to the data are agreed in a contract.")
					font.pixelSize: Style.fontSizeS
					color: Style.inactiveTextColor
				}
			}

			Component {
				id: codePageComp

				Item {
					GroupElementView {
						anchors.top: parent.top
						anchors.topMargin: Style.marginL
						width: parent.width

						TextInputElementView {
							objectName: "AddPartnerCode"
							name: qsTr("Partner's code")
							description: qsTr("Organizations do not see each other: the partner gives you its code")
							placeHolderText: qsTr("Enter code...")
							onTextChanged: addContent.code = text.trim()
							Component.onCompleted: text = addDialog.initialCode
						}
					}
				}
			}

			Component {
				id: directoryPageComp

				Item {
					GroupElementView {
						anchors.top: parent.top
						anchors.topMargin: Style.marginL
						width: parent.width

						CollectionSelectElementView {
							objectName: "AddPartnerDirectorySelect"
							name: qsTr("Organization")
							description: qsTr("Only the organizations listed in the directory are found")
							placeHolderText: qsTr("Choose an organization")
							filterPlaceholder: qsTr("Name or industry")
							dataProvider: addDialog.directoryDataProvider
							selectedId: addContent.targetTenantId
							selectedText: addContent.targetTenantName
							onItemSelected: {
								addContent.targetTenantName = item ? (item.title || item.tenantName || "") : ""
								addContent.targetTenantId = itemId
							}
						}
					}
				}
			}

			Component {
				id: userPageComp

				Item {
					GroupElementView {
						anchors.top: parent.top
						anchors.topMargin: Style.marginL
						width: parent.width

						TextInputElementView {
							objectName: "AddPartnerIdentifier"
							name: qsTr("Login or e-mail")
							placeHolderText: qsTr("Enter the login or e-mail...")
							onTextChanged: addContent.identifier = text.trim()
						}
					}
				}
			}
		}
	}
}
