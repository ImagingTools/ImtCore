import QtQuick 2.12
import QtTest 1.12
import imtauthgui 1.0

/**
	The overview of an organization lists what waits for its answer, one row a kind, and leads to the section that answers it.
*/
TestCase {
	id: testCase

	name: "TenantOverviewPage"
	when: windowShown

	Component {
		id: pageComp

		TenantOverviewPage {
			width: 900
			height: 600
		}
	}

	Component {
		id: spyComp

		SignalSpy {
			signalName: "openPageRequested"
		}
	}

	function init(){
		failOnWarning(/ReferenceError|TypeError/)
	}

	function createPage(properties){
		// TestCase itself is invisible, the page needs a visible parent
		let page = createTemporaryObject(pageComp, testCase.parent, properties)
		verify(page !== null)
		return page
	}

	function rowTitle(page, objectName){
		let row = findChild(page, objectName)
		return findChild(row, "OverviewRowTitle").text
	}

	function test_onlyWhatWaitsIsListed(){
		let page = createPage({"shownPageIds": ["AddressBook", "UserConnections", "ContractProposals"],
							   "partnerRequestCount": 2, "userRequestCount": 0, "proposalCount": 1})
		verify(findChild(page, "OverviewPartnerRequests").visible)
		verify(!findChild(page, "OverviewUserRequests").visible)
		verify(findChild(page, "OverviewProposals").visible)
		verify(!findChild(page, "OverviewEmptyText").visible)
		compare(page.waitingCount, 3)
		compare(findChild(page, "OverviewWaitingHeader").text, "Waiting for your answer (3)")
		compare(rowTitle(page, "OverviewPartnerRequests"), "2 organization(s) ask to join the address book")
	}

	function test_aRowLeadsToItsSection(){
		let page = createPage({"shownPageIds": ["AddressBook"], "partnerRequestCount": 1})
		let spy = createTemporaryObject(spyComp, testCase, {"target": page})
		let button = findChild(findChild(page, "OverviewPartnerRequests"), "OverviewOpenButton")
		mouseClick(button)
		compare(spy.count, 1)
		compare(spy.signalArguments[0][0], "AddressBook")
	}

	function test_theEmptyListSaysWhy_data(){
		return [
			{"tag": "loading", "count": -1, "text": "Loading…"},
			{"tag": "failed", "count": -2, "text": "The requests could not be read. Open the sections to see them."},
			{"tag": "nothing", "count": 0, "text": "Nothing waits for the answer of the organization."}
		]
	}

	function test_theEmptyListSaysWhy(data){
		let page = createPage({"shownPageIds": ["AddressBook"], "partnerRequestCount": data.count})
		let emptyText = findChild(page, "OverviewEmptyText")
		verify(emptyText.visible)
		compare(emptyText.text, data.text)
	}

	// A section the editor does not show, for the lack of a permission, is neither counted as loading nor offered
	function test_aHiddenSectionIsNotOffered(){
		let page = createPage({"shownPageIds": ["Contracts"]})
		verify(!page.isLoading)
		verify(!findChild(page, "OverviewMembersButton").visible)
		verify(!findChild(page, "OverviewAddressBookButton").visible)
		verify(findChild(page, "OverviewContractsButton").visible)
	}
}
