// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import QtTest 1.12
import Acf 1.0
import imtcontrols 1.0
import imtgui 1.0
import imtnotifygui 1.0

/**
	The answers of the server come in any order: a new notification that comes before the catalog of the types waits
	for it, so its popup never shows the id of the type.
*/
TestCase {
	id: testCase
	name: "NotificationCenterPopups"
	when: windowShown

	Component {
		id: clientComp

		NotificationApiClient {
			property var readIds: []

			function markRead(ids){
				readIds = readIds.concat(ids)
			}

			function start(){}
			function stop(){}
			function sync(pageSize, undeliveredSize){}
			function requestTypes(){}
			function acknowledgeDelivered(ids){}
		}
	}

	Component {
		id: popupContainerComp

		PopupContainer {
			property var texts: []

			function addMessage(type, text, autoClose, id){
				texts.push(text)
			}
		}
	}

	property var client: null
	property var popups: null
	property var previousContainer: null

	readonly property var item: ({
		"id": "n1", "typeId": "test.Invited", "severity": "Info", "subjectTypeId": "Organization", "subjectId": "o1", "subjectName": "Alfa",
		"actors": [{"name": "Anna"}], "arguments": [], "groupCount": 1, "isRead": false, "createdAt": "2026-01-01T00:00:00Z"
	})
	readonly property var types: [{"id": "test.Invited", "name": "Invitation", "icon": "", "message": "{actor} invited you to {subject}"}]

	function init(){
		testCase.previousContainer = PopupManager.popupContainer
		testCase.popups = createTemporaryObject(popupContainerComp, testCase)
		PopupManager.registerPopupContainer(testCase.popups)
		NotificationTypeRegistry.typesRevision = 0
		testCase.client = createTemporaryObject(clientComp, testCase)
		NotificationCenter.apiClient = testCase.client
		NotificationCenter.start()
	}

	function cleanup(){
		NotificationCenter.setOpenedSubject("", "")
		NotificationCenter.stop()
		NotificationCenter.apiClient = null
		PopupManager.registerPopupContainer(testCase.previousContainer)
	}

	function __showSubject(subjectId, shown){
		Events.sendEvent("NotificationSubjectShown", {"subjectTypeId": "Organization", "subjectId": subjectId, "shown": shown})
	}

	function __itemOf(id, subjectId){
		return Object.assign({}, testCase.item, {"id": id, "subjectId": subjectId, "subjectName": subjectId})
	}

	// What the user looks at is read at once and does not pop up, everything else does
	function test_theShownObjectIsNoNews(){
		testCase.client.typesReceived(testCase.types, [], "en")
		testCase.__showSubject("o1", true)
		testCase.client.syncReceived([testCase.item], [testCase.item], 1, 1, 1, "")
		compare(testCase.client.readIds, ["n1"])

		testCase.client.eventReceived("Created", [testCase.__itemOf("n2", "o1")], [], 1, "")
		testCase.client.eventReceived("Created", [testCase.__itemOf("n3", "o2")], [], 2, "")
		compare(testCase.client.readIds, ["n1", "n2"])
		compare(testCase.popups.texts, ["Anna invited you to o2"])
	}

	// The next view is shown before the previous one tells that it is hidden
	function test_theHiddenViewDoesNotCloseTheNextOne(){
		testCase.client.typesReceived(testCase.types, [], "en")
		testCase.__showSubject("o1", true)
		testCase.__showSubject("o2", true)
		testCase.__showSubject("o1", false)
		testCase.client.eventReceived("Created", [testCase.__itemOf("n2", "o2")], [], 1, "")
		compare(testCase.popups.texts.length, 0)

		testCase.__showSubject("o2", false)
		testCase.client.eventReceived("Created", [testCase.__itemOf("n3", "o2")], [], 2, "")
		compare(testCase.popups.texts, ["Anna invited you to o2"])
	}

	// Opening the object reads the notifications of it that are loaded already
	function test_openingTheObjectReadsItsNotifications(){
		testCase.client.typesReceived(testCase.types, [], "en")
		testCase.client.syncReceived([testCase.item, testCase.__itemOf("n2", "o2")], [], 2, 2, 0, "")
		testCase.__showSubject("o1", true)
		compare(testCase.client.readIds, ["n1"])
	}

	function test_thePopupWaitsForTheCatalog(){
		testCase.client.syncReceived([testCase.item], [testCase.item], 1, 1, 1, "")
		compare(testCase.popups.texts.length, 0)
		compare(NotificationCenter.unreadCount, 1)

		testCase.client.typesReceived(testCase.types, [], "en")
		compare(testCase.popups.texts, ["Anna invited you to Alfa"])
	}

	function test_theCatalogFirst(){
		testCase.client.typesReceived(testCase.types, [], "en")
		testCase.client.syncReceived([testCase.item], [testCase.item], 1, 1, 1, "")
		compare(testCase.popups.texts, ["Anna invited you to Alfa"])
	}

	function test_aFailedCatalogHoldsNoPopupBack(){
		testCase.client.syncReceived([testCase.item], [testCase.item], 1, 1, 1, "")
		testCase.client.requestFailed("No connection")
		compare(testCase.popups.texts, ["Alfa"])
	}

	function test_aLogoutForgetsTheWaitingOnes(){
		testCase.client.syncReceived([testCase.item], [testCase.item], 1, 1, 1, "")
		NotificationCenter.stop()
		NotificationCenter.start()
		testCase.client.typesReceived(testCase.types, [], "en")
		compare(testCase.popups.texts.length, 0)
	}
}
