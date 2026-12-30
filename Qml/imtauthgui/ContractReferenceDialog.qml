// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtcolgui 1.0
import imtauthgui 1.0

/**
 * ContractReferenceDialog
 *
 * A reference of a contract to another sent contract of the organization: the one it replaces,
 * the framework contract it is concluded under, or a related one. The contracts are searched on the server,
 * a portion at a time, so an organization with many contracts is never read whole.
 *
 * The result is read in onFinished from contentItem: contractId, contractNumber, contractName, referenceType.
 */
Dialog {
	id: referenceDialog

	width: Math.max(Style.sizeHintM, Math.min(ModalDialogManager.activeView.width - 2 * Style.marginXXL, Style.sizeHintXL))

	// ContractsApiClient
	property var contractsApiClient: null
	property string tenantId: ""
	// The contract the reference is chosen for: it is not offered
	property string excludedContractId: ""

	// The parameters of openDialog are set after the dialog is created: it is set up when it starts
	onStarted: {
		addButton(Enums.ok, qsTr("Add"), false, false, "primary")
		addButton(Enums.cancel, qsTr("Cancel"), true)
		if (referenceDialog.contentItem)
			referenceDialog.contentItem.init()
	}

	contentComp: Component {
		Item {
			id: referenceContent

			width: referenceDialog.width
			height: referenceColumn.height + 2 * Style.marginXL

			property string contractId: ""
			property string contractNumber: ""
			property string contractName: ""
			readonly property string referenceType: typeModel.idAt(typeCB.currentIndex) !== "" ? typeModel.idAt(typeCB.currentIndex) : "Related"

			onContractIdChanged: referenceDialog.setButtonEnabled(Enums.ok, referenceContent.contractId !== "")

			function init() {
				typeCB.currentIndex = typeModel.fill(ContractTexts.referenceTypeItems(), "id", "name", "Related")
			}

			// A row of the choice of the contract
			function rowOf(contract) {
				var number = contract.number || ""
				var name = contract.name || ""
				return {"id": contract.id, "title": number !== "" ? number + " " + name : name, "number": number, "name": name}
			}

			ContractListDataProvider {
				id: contractsProvider
				pageSize: 20
				contractsApiClient: referenceDialog.contractsApiClient
				tenantId: referenceDialog.tenantId
				sentOnly: true
				excludedContractId: referenceDialog.excludedContractId
				rowBuilder: referenceContent
			}

			ChoiceModel {
				id: typeModel
			}

			Column {
				id: referenceColumn

				anchors.top: parent.top
				anchors.topMargin: Style.marginXL
				anchors.left: parent.left
				anchors.leftMargin: Style.marginXL
				anchors.right: parent.right
				anchors.rightMargin: Style.marginXL

				spacing: Style.marginL

				GroupElementView {
					width: parent.width

					CollectionSelectElementView {
						id: contractSelect
						objectName: "ContractReferenceSelect"
						name: qsTr("Contract")
						placeHolderText: qsTr("Choose a sent contract")
						filterPlaceholder: qsTr("Number or name")
						isSelectionRequired: true
						errorText: qsTr("Choose the contract")
						dataProvider: contractsProvider
						selectedId: referenceContent.contractId
						selectedText: referenceContent.contractNumber !== "" ? referenceContent.contractNumber + " " + referenceContent.contractName : referenceContent.contractName
						onItemSelected: {
							referenceContent.contractNumber = item ? (item.number || "") : ""
							referenceContent.contractName = item ? (item.name || "") : ""
							referenceContent.contractId = itemId
						}
					}

					ComboBoxElementView {
						id: typeCB
						isRequired: true
						isSelectionRequired: true
						errorText: qsTr("Choose how the contracts are related")
						name: qsTr("Reference")
						model: typeModel
					}
				}
			}
		}
	}
}
