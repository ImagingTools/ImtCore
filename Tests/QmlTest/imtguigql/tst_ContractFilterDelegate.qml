// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import QtTest 1.12
import Acf 1.0
import imtcontrols 1.0
import imtcolgui 1.0
import imtguigql 1.0
import imtqmltest 1.0

TestCase {
	id: testCase
	name: "ContractFilterDelegate"
	when: windowShown

	Component {
		id: dialogViewComp
		DialogManagerView {
			width: 1000
			height: 800
		}
	}

	Component {
		id: filterComp
		ContractFilterDelegate {
			width: 200
			height: 30
		}
	}

	function init() {
		GqlTestTransport.reset()
	}

	function cleanup() {
		while (ModalDialogManager.count > 0)
			ModalDialogManager.closeDialog()
	}

	function findItem(item, check) {
		if (check(item))
			return item
		for (let i = 0; i < item.children.length; ++i) {
			let found = findItem(item.children[i], check)
			if (found)
				return found
		}
		return null
	}

	function requestsOf(commandId) {
		let result = []
		let requests = GqlTestTransport.requests()
		for (let i = 0; i < requests.length; i++) {
			let request = GqlTestTransport.parseRequest(requests[i].body)
			verify(request.parsed, "server-side parser rejected: " + requests[i].body)
			if (request.commandId === commandId)
				result.push(request)
		}
		return result
	}

	function openPopup() {
		const dialogView = createTemporaryObject(dialogViewComp, testCase.parent)
		const filter = createTemporaryObject(filterComp, testCase.parent)
		verify(filter !== null)
		wait(50)
		compare(GqlTestTransport.requestCount, 0, "Nothing is read before the chip is opened")

		filter.openFilter()
		let popup = null
		tryVerify(function() {
			popup = findItem(dialogView, function(item) { return item.dataProvider !== undefined && item.handleItemClick !== undefined })
			return popup !== null
		}, 3000, "The options open")
		return {filter: filter, popup: popup}
	}

	function test_contractsAreSearchedOnTheServerAfterTheFixedOptions() {
		GqlTestTransport.queueResponse("GetContracts",
			'{"data":{"GetContracts":{"contracts":[{"id":"c2","number":"K-2","name":"Frame"},{"id":"c3","number":"","name":"Unnumbered"}],"totalCount":2}}}')
		const ctx = openPopup()
		const provider = ctx.popup.dataProvider
		tryVerify(function() { return provider.items.length === 4 }, 3000, "The fixed options and the contracts")

		const read = requestsOf("GetContracts")
		compare(read.length, 1)
		const input = read[0].params.input
		compare(input.sentOnly, true)
		compare(input.myGroupsOnly, false)
		compare(Number(input.offset), 0)
		// The portion holds the two fixed options too
		compare(Number(input.count), provider.pageSize - 2)
		compare(requestsOf("GetRelatedTenants").length, 0)

		compare(provider.items[0].id, "WithContract")
		compare(provider.items[1].id, "WithoutContract")
		compare(provider.items[2].title, "K-2 Frame")
		compare(provider.items[3].title, "Unnumbered")
		verify(!provider.hasMore)

		ctx.popup.handleItemClick("c2", 2)
		compare(ctx.filter.contractFilter, "c2")
		compare(ctx.filter.selectedText, "K-2 Frame")
		verify(ctx.filter.isActive)

		ctx.filter.clearFilter(true)
		compare(ctx.filter.contractFilter, "")
		verify(!ctx.filter.isActive)
	}

	function test_searchedTextSendsNoFixedOptionsAndCountsFromZero() {
		GqlTestTransport.queueResponse("GetContracts", '{"data":{"GetContracts":{"contracts":[],"totalCount":0}}}')
		GqlTestTransport.queueResponse("GetContracts", '{"data":{"GetContracts":{"contracts":[{"id":"c2","number":"K-2","name":"Frame"}],"totalCount":1}}}')
		const ctx = openPopup()
		const provider = ctx.popup.dataProvider
		tryVerify(function() { return requestsOf("GetContracts").length === 1 })
		tryVerify(function() { return provider.items.length === 2 })

		provider.fetch("fra")
		tryVerify(function() { return requestsOf("GetContracts").length === 2 })
		const input = requestsOf("GetContracts")[1].params.input
		compare(input.text, "fra")
		compare(Number(input.offset), 0)
		compare(Number(input.count), provider.pageSize)
		tryVerify(function() { return provider.items.length === 1 })
		compare(provider.items[0].id, "c2")
	}

	// A member who may not view the contracts gets the ones documents can be shared under, each once
	function test_memberGetsTheSharingContracts() {
		GqlTestTransport.queueResponse("GetContracts", '{"data":{"GetContracts":{"errorMessage":"No right"}}}')
		GqlTestTransport.queueResponse("GetRelatedTenants", '{"data":{"GetRelatedTenants":{"relatedTenants":['
			+ '{"tenantId":"p1","sharingContracts":[{"contractId":"c2","number":"K-2","name":"Frame"},{"contractId":"c4","number":"K-4","name":"Supply"}]},'
			+ '{"tenantId":"p2","sharingContracts":[{"contractId":"c2","number":"K-2","name":"Frame"}]}]}}}')
		const ctx = openPopup()
		const provider = ctx.popup.dataProvider
		tryVerify(function() { return provider.items.length === 4 }, 3000, "The fixed options and the sharing contracts")
		compare(provider.items[2].id, "c2")
		compare(provider.items[3].id, "c4")
		compare(requestsOf("GetRelatedTenants").length, 1)

		// Searched in the contracts read: no new request
		provider.fetch("supp")
		tryVerify(function() { return provider.items.length === 1 })
		compare(provider.items[0].id, "c4")
		compare(requestsOf("GetRelatedTenants").length, 1)
		compare(requestsOf("GetContracts").length, 1)
	}

	function test_failedReadShowsTheError() {
		GqlTestTransport.queueResponse("GetContracts", '{"data":{"GetContracts":{"errorMessage":"No right"}}}')
		GqlTestTransport.queueResponse("GetRelatedTenants", '{"data":{"GetRelatedTenants":{"errorMessage":"Not reachable"}}}')
		const ctx = openPopup()
		const provider = ctx.popup.dataProvider
		tryVerify(function() { return provider.error !== null }, 3000)
		compare(provider.error.message, "Not reachable")
		compare(provider.items.length, 0)
	}
}
