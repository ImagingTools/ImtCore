import QtQuick 2.15
import QtTest 1.12
import imtgui 1.0

/**
	The ports of a server: one with a single port for HTTP and WebSocket has no field for a second one.
*/
TestCase {
	id: testCase

	name: "ServerConnectionParamElementView"
	when: windowShown

	Component {
		id: viewComp

		ServerConnectionParamElementView {
			width: 600
			httpPort: 7778
		}
	}

	function test_twoPorts(){
		// TestCase itself is invisible, the view needs a visible parent
		let view = createTemporaryObject(viewComp, testCase.parent, {wsPort: 8778})
		waitForRendering(view)

		verify(view.httpPortInput.visible)
		verify(view.wsPortInput.visible)
	}

	function test_singlePort(){
		let view = createTemporaryObject(viewComp, testCase.parent, {isSinglePort: true})
		waitForRendering(view)
		let height = view.height

		verify(view.httpPortInput.visible)
		verify(!view.wsPortInput.visible)
		verify(view.httpPortInput.description.indexOf("WebSocket") >= 0)

		view.isSinglePort = false
		tryVerify(function(){ return view.wsPortInput.visible && view.height > height }, 5000, "The hidden field leaves no gap")
	}
}
