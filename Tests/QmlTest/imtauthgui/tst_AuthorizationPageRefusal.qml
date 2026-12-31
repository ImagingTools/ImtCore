import QtQuick 2.12
import QtTest 1.12
import imtcontrols 1.0
import imtgui 1.0
import imtauthgui 1.0
import imtqmltest 1.0

// A refused sign-in is told by a popup message and not longer than until the next attempt
TestCase {
	id: testCase
	name: "AuthorizationPageRefusal"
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

	PopupContainer {
		id: popupContainer
		width: 400
		height: 400
	}

	property var previousPopups: null

	function isRefusalShown(){
		return popupContainer.findMessage("LoginFailed") >= 0
	}

	function hasText(item, text){
		if (item.text === text){
			return true
		}
		for (let i = 0; i < item.children.length; ++i){
			if (hasText(item.children[i], text)){
				return true
			}
		}
		return false
	}

	function verifyRefusal(text){
		tryVerify(function(){ return testCase.isRefusalShown() && testCase.hasText(popupContainer, text) })
	}

	function init(){
		GqlTestTransport.reset()
		popupContainer.clear()
		previousPopups = PopupManager.popupContainer
		PopupManager.registerPopupContainer(popupContainer)
	}

	function cleanup(){
		PopupManager.registerPopupContainer(previousPopups)
		GqlTestTransport.reset()
		AuthorizationController.systemUseNotificationText = ""
		AuthorizationController.systemUseNotificationAcknowledgmentRequired = false
	}

	// No answer of the server says nothing about the password: it stays for the next attempt
	function test_unreachableServerKeepsThePassword(){
		let page = createTemporaryObject(pageComp, testCase.parent)
		findChild(page, "LoginInput").text = "carol"
		findChild(page, "PasswordInput").text = "secret"
		GqlTestTransport.queueStatus("Authorization", 500)
		AuthorizationController.login("carol", "secret")
		testCase.verifyRefusal("The server cannot be reached. Check the connection and try again.")
		compare(findChild(page, "PasswordInput").text, "secret")
	}

	// Without the acceptance the reason is told; it goes with the acceptance
	function test_acceptedNoticeRemovesTheRefusal(){
		let page = createTemporaryObject(pageComp, testCase.parent)
		AuthorizationController.systemUseNotificationText = "Authorized use only"
		AuthorizationController.systemUseNotificationAcknowledgmentRequired = true
		findChild(page, "LoginInput").text = "carol"
		findChild(page, "PasswordInput").text = "secret"

		page.showRefusal("Accept the notice above to sign in")
		testCase.verifyRefusal("Accept the notice above to sign in")
		findChild(page, "SystemUseNotificationCheckBox").checkState = Qt.Checked
		verify(!testCase.isRefusalShown())
	}

	// A form higher than the window is scrolled, and the keyboard reads a long notice to its end
	function test_longNoticeInALowWindow(){
		let page = createTemporaryObject(pageComp, testCase.parent)
		page.height = 400
		// The page asks for the notice itself; the answer would replace the text of the test
		tryCompare(AuthorizationController, "systemUseNotificationLoading", false)
		AuthorizationController.systemUseNotificationText = "Authorized use only. ".repeat(100)
		let pageScroll = findChild(page, "SignInScroll")
		tryVerify(function(){ return pageScroll.contentHeight > page.height })

		let notice = findChild(page, "SystemUseNotificationScroll")
		tryVerify(function(){ return notice.activeFocusOnTab })
		notice.forceActiveFocus()
		for (let i = 0; i < 100; i++){
			keyClick(Qt.Key_Down)
		}
		fuzzyCompare(notice.contentY, notice.contentHeight - notice.height, 1)

		pageScroll.contentY = pageScroll.contentHeight - pageScroll.height
		page.height = 1000
		tryCompare(pageScroll, "contentY", 0)
	}

	// The page stays until the application is loaded: a second sign-in would leave the organization chosen at the first one
	function test_signInIsNotOfferedAgainAfterIt(){
		let page = createTemporaryObject(pageComp, testCase.parent)
		findChild(page, "LoginInput").text = "carol"
		findChild(page, "PasswordInput").text = "secret"
		let button = findChild(page, "LoginButton")
		tryCompare(button, "enabled", true)

		page.isAuthenticating = true
		AuthorizationController.loggedIn()
		verify(!button.enabled)
	}

	function test_refusalIsShownUntilTheNextAttempt(){
		let page = createTemporaryObject(pageComp, testCase.parent)
		verify(!testCase.isRefusalShown())

		findChild(page, "LoginInput").text = "carol"
		findChild(page, "PasswordInput").text = "wrong"
		AuthorizationController.loginFailed("Invalid login or password")
		testCase.verifyRefusal("Invalid login or password")
		verify(!testCase.hasText(page, "Invalid login or password"), "Not in the form")
		compare(findChild(page, "PasswordInput").text, "")

		page.isAuthenticating = true
		verify(!testCase.isRefusalShown())
	}
}
