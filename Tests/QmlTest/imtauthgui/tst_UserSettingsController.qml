// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import QtTest 1.12
import imtauthgui 1.0
import imtqmltest 1.0

// Every caller of getSettings() is called back: the sign-in page stays locked until then
TestCase {
	id: testCase

	name: "UserSettingsController"

	Component {
		id: controllerComp

		UserSettingsController {
		}
	}

	property var calls: []

	function init(){
		GqlTestTransport.reset()
		testCase.calls = []
	}

	function cleanup(){
		GqlTestTransport.reset()
	}

	function call(name){
		return function(){
			testCase.calls.push(name)
		}
	}

	function test_overlappingRequestsCallEveryoneBack(){
		let controller = createTemporaryObject(controllerComp, testCase)
		GqlTestTransport.queueDelay("GetSettings", 100)
		GqlTestTransport.queueDelay("GetSettings", 200)
		controller.getSettings(call("sign-in"))
		controller.getSettings(call("permissions"))
		tryVerify(function(){ return testCase.calls.length === 2 })
		wait(200)
		compare(testCase.calls, ["sign-in", "permissions"])
	}

	function test_aRequestWithoutCallbackTakesNoneAway(){
		let controller = createTemporaryObject(controllerComp, testCase)
		GqlTestTransport.queueDelay("GetSettings", 100)
		GqlTestTransport.queueDelay("GetSettings", 200)
		controller.getSettings(call("sign-in"))
		controller.getSettings()
		tryVerify(function(){ return testCase.calls.length === 1 })
	}

	function test_aFailureCallsBackToo(){
		let controller = createTemporaryObject(controllerComp, testCase)
		GqlTestTransport.queueStatus("GetSettings", 500)
		controller.getSettings(call("sign-in"))
		tryVerify(function(){ return testCase.calls.length === 1 })
	}
}
