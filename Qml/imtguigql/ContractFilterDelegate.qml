// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtgui 1.0
import imtcontrols 1.0
import imtcolgui 1.0
import imtguigql 1.0
import imtauthgui 1.0
import imtauthContractsSdl 1.0
import imtbaseComplexCollectionFilterSdl 1.0

/**
 * Filter chip choosing the documents of a collection by the contracts they are shared under:
 * shared under any contract, under none, or under one contract of the organization.
 * Without a selection all documents are listed. The choice is sent as a request header, not as a field filter.
 *
 * Nothing is read before the chip is opened. Then the contracts are searched on the server a portion at a time
 * (GetContracts, the sent ones), so an organization with many contracts is never read whole. A member who may not
 * view the contracts gets the ones documents can be shared under from GetRelatedTenants, which every member reads.
 */
FilterDelegateBase {
	id: filterDelegate

	name: qsTr("Contracts")
	isActive: filterDelegate.contractFilter !== ""
	mainButtonText: filterDelegate.contractFilter !== "" ? filterDelegate.selectedText : filterDelegate.name

	property CollectionFilter collectionFilter: null

	// WithContract, WithoutContract or the id of a contract; empty for all documents
	property string contractFilter: ""
	property string selectedText: ""
	property int popupItemWidth: Style.sizeHintS

	// The contracts documents can be shared under, for a member who may not view the contracts; null until read
	property var __sharingContracts: null

	function setContractFilter(contractFilter, text, beQuiet){
		filterDelegate.contractFilter = contractFilter
		filterDelegate.selectedText = text
		if (!beQuiet && filterDelegate.collectionFilter){
			filterDelegate.collectionFilter.filterChanged()
		}
	}

	onOpenFilter: {
		// The contracts documents can be shared under are read again for every opening
		filterDelegate.__sharingContracts = null
		let point = filterDelegate.popupPoint()
		ModalDialogManager.openDialog(popupComp, {"x": point.x, "y": point.y})
	}

	onClearFilter: {
		if (filterDelegate.contractFilter !== ""){
			filterDelegate.setContractFilter("", "", beQuiet)
		}
	}

	Connections {
		target: filterDelegate.collectionFilter

		function onCleared(beQuiet){
			filterDelegate.clearFilter(beQuiet)
		}
	}

	function contractRow(contractId, number, name){
		return {"id": contractId, "title": number !== "" ? number + " " + name : name}
	}

	// The fixed options come first, before the contracts, while no text is searched
	function fixedRows(text){
		if (text !== ""){
			return []
		}

		return [{"id": "WithContract", "title": qsTr("Shared under a contract")},
				{"id": "WithoutContract", "title": qsTr("Not shared under a contract")}]
	}

	FilterableSelectDataProvider {
		id: optionsProvider

		multiSelect: false
		pageSize: 20

		function executeRequest(requestId, count, offset, filter){
			let text = filter || ""
			let fixed = filterDelegate.fixedRows(text)
			// The first portion starts with the fixed rows: the contracts after them are counted from 0
			let head = offset === 0 ? fixed : []
			let contractOffset = Math.max(0, offset - fixed.length)
			let contractCount = Math.max(1, count - head.length)

			if (filterDelegate.__sharingContracts !== null){
				optionsProvider.onRequestSuccess(requestId, head.concat(filterDelegate.sharingPage(text, contractOffset, contractCount)))
				return
			}

			filterDelegate.readContracts(text, contractOffset, contractCount, function(rows, errorText){
				if (rows !== null){
					optionsProvider.onRequestSuccess(requestId, head.concat(rows))
				}
				else if (filterDelegate.__sharingContracts !== null){
					optionsProvider.onRequestSuccess(requestId, head.concat(filterDelegate.sharingPage(text, contractOffset, contractCount)))
				}
				else{
					optionsProvider.onRequestError(requestId, errorText, "READ_FAILED")
				}
			})
		}

		// A selection is kept with its text: nothing to resolve
		function executeFetchByIds(requestId, ids){
			optionsProvider.onFetchByIdsSuccess(requestId, [])
		}
	}

	// A portion of the sent contracts of the organization; when the user may not view them, the contracts
	// documents can be shared under are read once instead and the callback gets null with them in __sharingContracts
	function readContracts(text, offset, count, callback){
		let request = requestComp.createObject(filterDelegate, {"gqlCommandId": ImtauthContractsSdlCommandIds.s_getContracts})
		request.done = function(data, errorText){
			if (data){
				let rows = []
				let contracts = data.contracts ? data.contracts : []
				for (let i = 0; i < contracts.length; i++){
					rows.push(filterDelegate.contractRow(contracts[i].id ? String(contracts[i].id) : "",
														 contracts[i].number ? String(contracts[i].number) : "", contracts[i].name ? String(contracts[i].name) : ""))
				}
				callback(rows, "")
				return
			}

			// Refused, or not read: the contracts documents can be shared under, which every member reads
			filterDelegate.readSharingContracts(function(isRead, sharingErrorText){
				callback(null, isRead ? "" : (sharingErrorText || errorText))
			})
		}

		let input = getContractsInputComp.createObject(filterDelegate)
		input.m_tenantId = AuthorizationController.getTenantId()
		input.m_text = text
		input.m_myGroupsOnly = false
		input.m_sentOnly = true
		input.m_excludedContractId = ""
		input.m_offset = offset
		input.m_count = count
		request.send(input)
		input.destroy()
	}

	function readSharingContracts(callback){
		let request = requestComp.createObject(filterDelegate, {"gqlCommandId": ImtauthContractsSdlCommandIds.s_getRelatedTenants})
		request.done = function(data, errorText){
			if (!data){
				callback(false, errorText)
				return
			}

			let rows = []
			let addedIds = {}
			let tenants = data.relatedTenants ? data.relatedTenants : []
			for (let i = 0; i < tenants.length; i++){
				let contracts = tenants[i].sharingContracts ? tenants[i].sharingContracts : []
				for (let j = 0; j < contracts.length; j++){
					let contractId = contracts[j].contractId ? String(contracts[j].contractId) : ""
					if (contractId !== "" && !addedIds[contractId]){
						addedIds[contractId] = true
						rows.push(filterDelegate.contractRow(contractId, contracts[j].number ? String(contracts[j].number) : "", contracts[j].name ? String(contracts[j].name) : ""))
					}
				}
			}

			filterDelegate.__sharingContracts = rows
			callback(true, "")
		}

		let input = contractTenantInputComp.createObject(filterDelegate)
		input.m_tenantId = AuthorizationController.getTenantId()
		request.send(input)
		input.destroy()
	}

	// The contracts documents can be shared under are few per partner, read once and searched here
	function sharingPage(text, offset, count){
		let needle = text.toLowerCase()
		let rows = []
		let contracts = filterDelegate.__sharingContracts
		for (let i = 0; i < contracts.length; i++){
			if (needle === "" || contracts[i].title.toLowerCase().indexOf(needle) >= 0){
				rows.push(contracts[i])
			}
		}

		return rows.slice(offset, offset + count)
	}

	Component {
		id: getContractsInputComp

		GetContractsInput {
		}
	}

	Component {
		id: contractTenantInputComp

		ContractTenantInput {
		}
	}

	// One request: the answer goes to its own callback
	Component {
		id: requestComp

		GqlSdlRequestSender {
			id: request

			property var done: null

			function finish(data, errorText){
				let callback = request.done
				if (!callback){
					return
				}

				request.done = null
				request.destroy()
				callback(data, errorText)
			}

			function onResult(data){
				if (!data || (data.errorMessage && data.errorMessage !== "")){
					request.finish(null, data && data.errorMessage ? String(data.errorMessage) : qsTr("Could not load contracts"))
					return
				}

				request.finish(data, "")
			}

			function onError(message, type){
				request.finish(null, message || qsTr("Could not load contracts"))
			}

			onFinished: {
				if (status < 0){
					request.finish(null, qsTr("Could not load contracts"))
				}
			}
		}
	}

	Component {
		id: popupComp

		FilterableSelectPopup {
			id: popup

			dataProvider: optionsProvider
			itemWidth: filterDelegate.popupItemWidth
			filterPlaceholder: qsTr("Number or name")
			preselectedIds: filterDelegate.contractFilter !== "" ? [filterDelegate.contractFilter] : []
			knownItems: filterDelegate.contractFilter !== "" ? [{"id": filterDelegate.contractFilter, "title": filterDelegate.selectedText}] : []

			onItemSelected: {
				let item = popup.getItem(index)
				filterDelegate.setContractFilter(itemId, item ? item.title : itemId, false)
			}
		}
	}
}
