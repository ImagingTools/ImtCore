// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.15
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtcolgui 1.0
import imtauthgui 1.0

/**
 * ContractPartyDialog
 *
 * A party of a contract: the organization and its role.
 * The organization is chosen from the candidates (the address book and the parties of concluded contracts), searched
 * on the server a portion at a time, typed as a connection code (byCode), or fixed when only the role of a party
 * changes (fixedTenantId).
 *
 * The result is read in onFinished from contentItem: tenantId, tenantName, code, roleId, roleName.
 */
Dialog {
	id: partyDialog

	width: Math.max(Style.sizeHintM, Math.min(ModalDialogManager.activeView.width - 100, Style.sizeHintXL))

	// ContractsApiClient, for the candidates
	property var contractsApiClient: null
	property string tenantId: ""
	// The organizations not to offer: the parties already chosen
	property var excludedTenantIds: []
	// [{roleId, name}]
	property var roles: []
	property bool byCode: false
	property string fixedTenantId: ""
	property string fixedTenantName: ""
	property string initialRoleId: ""

	readonly property bool __choosesTenant: !partyDialog.byCode && partyDialog.fixedTenantId === ""

	// The parameters of openDialog are set after the dialog is created: it is set up when it starts
	onStarted: {
		addButton(Enums.ok, partyDialog.fixedTenantId !== "" ? qsTr("Change role") : qsTr("Add party"), partyDialog.fixedTenantId !== "", false, "primary")
		addButton(Enums.cancel, qsTr("Cancel"), true)
		if (partyDialog.contentItem)
			partyDialog.contentItem.init()
	}

	function __updateOk(content) {
		if (!partyDialog.buttons)
			return
		// Every party of a contract has a role
		var ready = partyDialog.fixedTenantId !== ""
		if (partyDialog.byCode)
			ready = content.code !== ""
		else if (partyDialog.__choosesTenant)
			ready = content.tenantId !== ""
		partyDialog.buttons.setButtonState(Enums.ok, ready && content.roleId !== "")
	}

	contentComp: Component {
		Item {
			id: partyContent

			width: partyDialog.width
			height: partyColumn.height + 2 * Style.marginXL

			readonly property string tenantId: partyDialog.fixedTenantId !== "" ? partyDialog.fixedTenantId : partyContent.chosenTenantId
			readonly property string tenantName: partyDialog.fixedTenantId !== "" ? partyDialog.fixedTenantName : partyContent.chosenTenantName
			property string chosenTenantId: ""
			property string chosenTenantName: ""
			readonly property string code: codeInput.text.trim()
			readonly property string roleId: roleModel.idAt(roleCB.currentIndex)
			readonly property string roleName: roleModel.nameAt(roleCB.currentIndex)

			onTenantIdChanged: {
				partyDialog.__updateOk(partyContent)
			}

			onCodeChanged: {
				partyDialog.__updateOk(partyContent)
			}

			onRoleIdChanged: {
				partyDialog.__updateOk(partyContent)
			}

			function init() {
				roleCB.currentIndex = roleModel.fill(partyDialog.roles, "roleId", "name", partyDialog.initialRoleId)
				partyDialog.__updateOk(partyContent)
			}

			ContractPartyCandidateDataProvider {
				id: candidatesProvider
				contractsApiClient: partyDialog.contractsApiClient
				tenantId: partyDialog.tenantId
				excludedTenantIds: partyDialog.excludedTenantIds
			}

			ChoiceModel {
				id: roleModel
			}

			Column {
				id: partyColumn

				anchors.top: parent.top
				anchors.topMargin: Style.marginXL
				anchors.left: parent.left
				anchors.leftMargin: Style.marginXL
				anchors.right: parent.right
				anchors.rightMargin: Style.marginXL

				spacing: Style.marginL

				BaseText {
					width: parent.width
					visible: partyDialog.__choosesTenant
					wrapMode: Text.WordWrap
					text: qsTr("The organizations of the address book and the parties of your concluded contracts.")
					font.pixelSize: Style.fontSizeS
					color: Style.inactiveTextColor
				}

				RegularExpressionValidator {
					id: codeValidator
					regularExpression: /^(?!\s*$).+/
				}

				GroupElementView {
					width: parent.width

					TextElementView {
						visible: partyDialog.fixedTenantId !== ""
						name: qsTr("Organization")
						text: partyDialog.fixedTenantName
					}

					CollectionSelectElementView {
						id: tenantSelect
						objectName: "ContractPartyTenantSelect"
						visible: partyDialog.__choosesTenant
						name: qsTr("Organization")
						placeHolderText: qsTr("Choose an organization")
						filterPlaceholder: qsTr("Name")
						isSelectionRequired: true
						errorText: qsTr("Choose the organization")
						dataProvider: candidatesProvider
						selectedId: partyContent.chosenTenantId
						selectedText: partyContent.chosenTenantName
						onItemSelected: {
							partyContent.chosenTenantName = item ? (item.tenantName || "") : ""
							partyContent.chosenTenantId = itemId
						}
					}

					TextInputElementView {
						id: codeInput
						isRequired: true
						showErrorWhenInvalid: true
						deferErrorUntilEdited: true
						errorText: qsTr("Enter the code the organization gave you")
						textInputValidator: codeValidator
						visible: partyDialog.byCode
						name: qsTr("Connection code")
						placeHolderText: qsTr("The code the organization gave you")
					}

					ComboBoxElementView {
						id: roleCB
						isRequired: true
						isSelectionRequired: true
						errorText: qsTr("Choose the role of the organization in the contract")
						name: qsTr("Role")
						model: roleModel
					}
				}
			}
		}
	}
}
