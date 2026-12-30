import QtQuick 2.12
import QtTest 1.12
import imtcontrols 1.0
import imtgui 1.0
import imtauthgui 1.0
import imtqmltest 1.0

// The choice of "Remember me" on the sign-in page must outlive the page: the page is closed when the session starts,
// and the next start of the application restores the session only if the choice is still stored
TestCase {
	id: testCase
	name: "AuthorizationPageRememberMe"
	when: windowShown
	width: 800
	height: 800

	Component {
		id: pageComp

		AuthorizationPage {
			width: 600
			height: 700
		}
	}

	function init(){
		GqlTestTransport.reset()
		AuthorizationController.rememberMe = false
	}

	function cleanup(){
		AuthorizationController.clearRefreshToken()
		GqlTestTransport.reset()
	}

	function rememberMeCheckBox(page){
		let checkBox = findChild(page, "RememberMeCheckBox")
		verify(checkBox !== null, "the page has the Remember me check box")
		return checkBox
	}

	function test_theChoiceIsGivenToTheController(){
		let page = createTemporaryObject(pageComp, testCase)

		compare(rememberMeCheckBox(page).checkState, Qt.Checked)
		compare(AuthorizationController.rememberMe, true)

		rememberMeCheckBox(page).checkState = Qt.Unchecked

		compare(AuthorizationController.rememberMe, false)
	}

	function test_theChoiceStaysAfterThePageIsClosed_data(){
		return [
			{"tag": "remembered", "checkState": Qt.Checked, "rememberMe": true, "stored": "true"},
			{"tag": "not remembered", "checkState": Qt.Unchecked, "rememberMe": false, "stored": "false"}
		]
	}

	function test_theChoiceStaysAfterThePageIsClosed(data){
		AuthorizationController.rememberMe = !data.rememberMe
		let page = createTemporaryObject(pageComp, testCase)
		rememberMeCheckBox(page).checkState = data.checkState
		compare(AuthorizationController.rememberMe, data.rememberMe)

		let isDestroyed = false
		page.Component.destruction.connect(function(){ isDestroyed = true })
		page.destroy()
		tryVerify(function(){ return isDestroyed }, 2000)
		wait(50)

		compare(AuthorizationController.rememberMe, data.rememberMe)
		compare(String(AuthorizationController.storage.value("Login_rememberMe", "")), data.stored)
	}
}
