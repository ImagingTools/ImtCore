// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import QtTest 1.12
import imtcolgui 1.0
import imtdocgui 1.0

// The rows of the data provider of a SimpleCollectionPage: taken however and whenever the provider answers, read once per moment
TestCase {
	id: testCase

	name: "SimpleCollectionPageProvider"
	when: windowShown

	QtObject {
		id: permissions

		function hasAnyPermission(ids){
			return true
		}
	}

	// Answers every request at once, inside fetch(), and counts them
	Component {
		id: syncProviderComp

		FilterableSelectDataProvider {
			id: syncProvider

			property int requestCount: 0
			property var rows: [{"id": "a", "title": "A"}, {"id": "b", "title": "B"}]

			function executeRequest(requestId, count, offset, filter){
				syncProvider.requestCount++
				syncProvider.onRequestSuccess(requestId, syncProvider.rows)
			}

			function executeFetchByIds(requestId, ids){
				syncProvider.onFetchByIdsSuccess(requestId, [])
			}
		}
	}

	// Keeps the requests to be answered by the test
	Component {
		id: heldProviderComp

		FilterableSelectDataProvider {
			id: heldProvider

			property var requests: []

			function executeRequest(requestId, count, offset, filter){
				let requests = heldProvider.requests.slice()
				requests.push(requestId)
				heldProvider.requests = requests
			}

			function executeFetchByIds(requestId, ids){
				heldProvider.onFetchByIdsSuccess(requestId, [])
			}
		}
	}

	Component {
		id: pageComp

		SimpleCollectionPage {
			width: 800
			height: 400
			stateManager: permissions
			columnIds: ["title"]
			columnNames: ["Title"]
		}
	}

	// A provider that answers inside fetch() is not missed
	function test_aSynchronousAnswerIsTaken(){
		const provider = createTemporaryObject(syncProviderComp, testCase)
		const page = createTemporaryObject(pageComp, testCase.parent, {"dataProvider": provider})
		verify(page !== null)
		tryVerify(function(){ return page.effectiveModel.length === 2 }, 1000)
		compare(provider.requestCount, 1)

		// Another provider that answers at once: its rows replace the old ones
		const other = createTemporaryObject(syncProviderComp, testCase, {"rows": [{"id": "c", "title": "C"}]})
		page.dataProvider = other
		tryVerify(function(){ return page.effectiveModel.length === 1 }, 1000)
		compare(page.effectiveModel[0].id, "c")
	}

	// A page hidden while the answer comes still takes its rows: shown again, it does not read them again
	function test_aHiddenPageTakesTheRows(){
		const provider = createTemporaryObject(heldProviderComp, testCase)
		const page = createTemporaryObject(pageComp, testCase.parent, {"dataProvider": provider})
		tryVerify(function(){ return provider.requests.length === 1 }, 1000)

		page.visible = false
		provider.onRequestSuccess(provider.requests[0], [{"id": "a", "title": "A"}])
		compare(page.effectiveModel.length, 1)

		page.visible = true
		wait(50)
		compare(provider.requests.length, 1, "Nothing is read again")
	}

	// The reads asked in one moment are one read
	function test_repeatedRefreshesReadOnce(){
		const provider = createTemporaryObject(heldProviderComp, testCase)
		const page = createTemporaryObject(pageComp, testCase.parent, {"dataProvider": provider})
		page.scheduleRefresh()
		page.scheduleRefresh()
		tryVerify(function(){ return provider.requests.length > 0 }, 1000)
		wait(50)
		compare(provider.requests.length, 1)

		// A refresh asked directly is not done a second time by the scheduled one
		page.scheduleRefresh()
		page.refresh()
		wait(50)
		compare(provider.requests.length, 2)
	}
}
