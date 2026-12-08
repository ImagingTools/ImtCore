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
 * The contracts come from GetContracts; a member who may not view the contracts gets the ones documents
 * can be shared under from GetRelatedTenants, which every member reads.
 */
OptionsFilterDelegate {
	id: filterDelegate

	name: qsTr("Contracts")

	// WithContract, WithoutContract or the id of a contract; empty for all documents
	property string contractFilter: ""

	function createOptions(){
		createAndAddOption("WithContract", qsTr("Shared under a contract"), "", true)
		createAndAddOption("WithoutContract", qsTr("Not shared under a contract"), "", true)
	}

	Component.onCompleted: {
		getContractsInput.m_tenantId = AuthorizationController.getTenantId()
		getContractsSender.send(getContractsInput)
	}

	onOptionSelectionChanged: {
		filterDelegate.contractFilter = optionIds.length > 0 ? String(optionIds[0]) : ""

		if (!beQuiet && filterDelegate.collectionFilter){
			filterDelegate.collectionFilter.filterChanged()
		}
	}

	function addContract(contractId, number, name){
		if (contractId === ""){
			return
		}

		filterDelegate.createAndAddOption(contractId, number !== "" ? number + " " + name : name, "", true)
	}

	function loadSharingContracts(){
		getRelatedTenantsSender.send(getContractsInput)
	}

	ContractTenantInput {
		id: getContractsInput
	}

	// The contracts of the organization become the options after the two above
	GqlSdlRequestSender {
		id: getContractsSender

		gqlCommandId: ImtauthContractsSdlCommandIds.s_getContracts

		function onResult(data){
			if (!data || (data.errorMessage && data.errorMessage !== "")){
				filterDelegate.loadSharingContracts()
				return
			}

			let contracts = data.contracts ? data.contracts : []
			for (let i = 0; i < contracts.length; i++){
				if (contracts[i].state !== "Draft"){
					filterDelegate.addContract(contracts[i].id ? String(contracts[i].id) : "", contracts[i].number ? String(contracts[i].number) : "", contracts[i].name ? String(contracts[i].name) : "")
				}
			}
		}

		function onError(message, type){
			filterDelegate.loadSharingContracts()
		}
	}

	// The contracts documents can be shared under now, once each
	GqlSdlRequestSender {
		id: getRelatedTenantsSender

		gqlCommandId: ImtauthContractsSdlCommandIds.s_getRelatedTenants

		function onResult(data){
			let addedIds = []
			let tenants = data && data.relatedTenants ? data.relatedTenants : []
			for (let i = 0; i < tenants.length; i++){
				let contracts = tenants[i].sharingContracts ? tenants[i].sharingContracts : []
				for (let j = 0; j < contracts.length; j++){
					let contractId = contracts[j].contractId ? String(contracts[j].contractId) : ""
					if (addedIds.indexOf(contractId) < 0){
						addedIds.push(contractId)
						filterDelegate.addContract(contractId, contracts[j].number ? String(contracts[j].number) : "", contracts[j].name ? String(contracts[j].name) : "")
					}
				}
			}
		}
	}
}
