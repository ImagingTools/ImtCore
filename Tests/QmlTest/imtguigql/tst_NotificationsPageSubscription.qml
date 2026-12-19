import QtQuick 2.12
import QtTest 1.12
import Acf 1.0
import imtcontrols 1.0
import imtguigql 1.0
import imtnotifygui 1.0

/**
	The page of the notifications reads its list again when the inbox changes (NotificationCenter): the servers have
	no subscription to changes of the collection "Notifications", so the page must not ask for one.
*/
TestCase {
	id: testCase
	name: "NotificationsPageSubscription"
	when: windowShown

	property var registeredQueries: []

	function onRegisterSubscription(parameters){
		testCase.registeredQueries.push(parameters && parameters["Client"] ? String(parameters["Client"].gqlCommandId) : "")
	}

	Component {
		id: pageComp

		NotificationsPage {
			width: 900
			height: 600
			tableViewParamsStoredServer: false
		}
	}

	function init(){
		testCase.registeredQueries = []
		Events.subscribeEvent("RegisterSubscription", testCase.onRegisterSubscription)
	}

	function cleanup(){
		Events.unSubscribeEvent("RegisterSubscription", testCase.onRegisterSubscription)
	}

	function test_thePageAsksForNoCollectionSubscription(){
		let page = createTemporaryObject(pageComp, testCase.parent)
		verify(page)
		wait(50)
		compare(page.subscriptionCommandId, "")
		for (let i = 0; i < testCase.registeredQueries.length; i++)
			verify(testCase.registeredQueries[i].indexOf("OnNotificationsCollectionChanged") < 0, testCase.registeredQueries[i])
	}
}
