import QtQuick 2.12
import QtTest 1.12
import Acf 1.0
import imtcontrols 1.0
import imtgui 1.0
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

	// Notes the popups instead of showing them
	Component {
		id: popupContainerComp

		PopupContainer {
			property var messages: []

			function addMessage(type, text, autoClose, id){
				messages.push(id)
			}
		}
	}

	function init(){
		testCase.registeredQueries = []
		Events.subscribeEvent("RegisterSubscription", testCase.onRegisterSubscription)
	}

	function cleanup(){
		Events.unSubscribeEvent("RegisterSubscription", testCase.onRegisterSubscription)
	}

	// What the session told itself does not pop up as a notification as well; every other notification does
	function test_noPopupForWhatIsToldAlready(){
		let container = createTemporaryObject(popupContainerComp, testCase)
		let previous = PopupManager.popupContainer
		PopupManager.registerPopupContainer(container)

		verify(!NotificationCenter.active, "The center is created before the event")
		Events.sendEvent("NotificationTold", {"typeId": "MembershipEnded", "subjectId": "org-1"})
		NotificationCenter.__openPopups([
			{"id": "told", "typeId": "MembershipEnded", "subjectId": "org-1"},
			{"id": "another-organization", "typeId": "MembershipEnded", "subjectId": "org-2"},
			{"id": "another-type", "typeId": "InvitationReceived", "subjectId": "org-1"}
		])
		NotificationCenter.__toldNotification.until = Date.now() - 1
		NotificationCenter.__openPopups([{"id": "later", "typeId": "MembershipEnded", "subjectId": "org-1"}])

		PopupManager.registerPopupContainer(previous)
		compare(container.messages, ["Notification_another-organization", "Notification_another-type", "Notification_later"])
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
