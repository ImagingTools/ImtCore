// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import QtTest 1.12
import imtguigql 1.0
import imtqmltest 1.0

TestCase {
	id: testCase

	name: "GqlRequestSender"

	Component {
		id: senderComp

		GqlRequestSender {
			id: sender

			gqlCommandId: "Search"

			// The answers in the order they came: "<text>:<context>"
			property var answers: []

			function onResult(data, context){
				let answers = sender.answers.slice()
				answers.push(data.getData("text") + ":" + context)
				sender.answers = answers
			}
		}
	}

	function init(){
		GqlTestTransport.reset()
	}

	function searchAnswer(text){
		return JSON.stringify({"data": {"Search": {"text": text}}})
	}

	function queueLateFirstAnswer(){
		GqlTestTransport.queueResponse("Search", searchAnswer("first"))
		GqlTestTransport.queueDelay("Search", 300)
		GqlTestTransport.queueResponse("Search", searchAnswer("second"))
	}

	// Without dropOutdatedResponses every answer comes with the params of its request
	function test_everyAnswerHasItsParams(){
		let sender = createTemporaryObject(senderComp, testCase)
		queueLateFirstAnswer()
		sender.send("p1")
		sender.send("p2")

		tryVerify(function(){ return sender.answers.length === 2 }, 3000)
		compare(sender.answers, ["second:p2", "first:p1"])
	}

	// A list keeps the answer of its last filter, however late the earlier one comes
	function test_outdatedAnswersAreDropped(){
		let sender = createTemporaryObject(senderComp, testCase, {"dropOutdatedResponses": true})
		queueLateFirstAnswer()
		sender.send("p1")
		sender.send("p2")

		tryVerify(function(){ return sender.answers.length === 1 }, 3000)
		wait(500)
		compare(sender.answers, ["second:2"])
	}

	function test_singleAnswerIsNotDropped(){
		let sender = createTemporaryObject(senderComp, testCase, {"dropOutdatedResponses": true})
		GqlTestTransport.queueResponse("Search", searchAnswer("only"))
		sender.send()

		tryVerify(function(){ return sender.answers.length === 1 }, 3000)
		verify(sender.isLatestResponse())
	}
}
