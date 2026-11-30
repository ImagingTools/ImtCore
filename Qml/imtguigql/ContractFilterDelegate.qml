// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import imtgui 1.0
import imtguigql 1.0
import imtauthgui 1.0
import imtauthContractsSdl 1.0

/**
 * Filter chip choosing the documents of a collection by the contracts they are shared under:
 * shared under any contract, under none, or under one contract of the organization.
 * Without a selection all documents are listed. The choice is sent as a request header, not as a field filter.
 */
OptionsFilterDelegate {
	id: filterDelegate

	name: qsTr("Contracts")

	// WithContract, WithoutContract or the id of a contract; empty for all documents
	property string contractFilter: ""

	Component.onCompleted: {
		createAndAddOption("WithContract", qsTr("Shared under a contract"), "", true)
		createAndAddOption("WithoutContract", qsTr("Not shared under a contract"), "", true)

		getContractsInput.m_tenantId = AuthorizationController.getTenantId()
		getContractsSender.send(getContractsInput)
	}

	onOptionSelectionChanged: {
		filterDelegate.contractFilter = optionIds.length > 0 ? String(optionIds[0]) : ""

		if (!beQuiet && filterDelegate.collectionFilter){
			filterDelegate.collectionFilter.filterChanged()
		}
	}

	ContractTenantInput {
		id: getContractsInput
	}

	// The contracts of the organization become the options after the two above
	GqlSdlRequestSender {
		id: getContractsSender

		gqlCommandId: ImtauthContractsSdlCommandIds.s_getContracts

		function onResult(data){
			let contracts = data && data.contracts ? data.contracts : []
			for (let i = 0; i < contracts.length; i++){
				let contractId = contracts[i].id ? String(contracts[i].id) : ""
				if (contractId === "" || contracts[i].state === "Draft"){
					continue
				}

				let number = contracts[i].number ? String(contracts[i].number) : ""
				let name = contracts[i].name ? String(contracts[i].name) : ""
				filterDelegate.createAndAddOption(contractId, number !== "" ? number + " " + name : name, "", true)
			}
		}
	}
}
