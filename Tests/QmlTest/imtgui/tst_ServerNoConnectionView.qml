// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import QtTest 1.12
import imtgui 1.0
import Acf 1.0

// The card of a lost connection finds its icon in the web application too: it has no qrc, the path must be relative
// to the module as in PopupContainer (the test application has no icons to load)
TestCase {
	id: testCase

	name: "ServerNoConnectionView"
	when: windowShown

	Component {
		id: viewComp

		ServerNoConnectionView {
			width: 800
			height: 600
		}
	}

	function findItem(item, objectName){
		if (item.objectName === objectName)
			return item
		for (let i = 0; i < item.children.length; ++i){
			let found = findItem(item.children[i], objectName)
			if (found)
				return found
		}
		return null
	}

	// The pages of the application are not seen under the card, at the start and after a lost connection
	function test_theApplicationIsCovered_data(){
		return [
			{"tag": "first connection", "loadingVisible": true},
			{"tag": "lost connection", "loadingVisible": false}
		]
	}

	function test_theApplicationIsCovered(data){
		const view = createTemporaryObject(viewComp, testCase.parent, {"loadingVisible": data.loadingVisible})
		verify(view !== null)
		compare(view.color.a, 1)
		compare(view.opacity, 1)
	}

	function test_theIconOfTheStateIsShown(){
		const view = createTemporaryObject(viewComp, testCase.parent, {"loadingVisible": false})
		verify(view !== null)
		const icon = findItem(view, "stateIcon")
		verify(icon !== null)
		compare(String(icon.source), "../../../Light/Icons/Alert_On_Normal.svg")

		view.loadingVisible = true
		compare(String(icon.source), "../../../Light/Icons/Info_On_Normal.svg")
	}

	// It is not always the connection that is missing
	function test_itTellsWhatItWaitsFor(){
		const view = createTemporaryObject(viewComp, testCase.parent)
		verify(!hasText(view, "Waiting for the authorization..."))
		view.progressText = "Waiting for the authorization..."
		verify(hasText(view, "Waiting for the authorization..."))
	}

	function hasText(item, text){
		if (item.text === text)
			return true
		for (let i = 0; i < item.children.length; ++i){
			if (hasText(item.children[i], text))
				return true
		}
		return false
	}
}
