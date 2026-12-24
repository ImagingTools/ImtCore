import QtQuick 2.12
import QtTest 1.12
import imtcontrols 1.0
import imtgui 1.0
import imtauthgui 1.0
import imtqmltest 1.0

// A refused sign-in is told in the form itself and not longer than until the next attempt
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

	function init(){
		GqlTestTransport.reset()
	}

	function cleanup(){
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
		tryCompare(page, "refusalText", "The server cannot be reached. Check the connection and try again.")
		compare(findChild(page, "PasswordInput").text, "secret")
	}

	// Without the acceptance the reason is told; it goes with the acceptance
	function test_acceptedNoticeRemovesTheRefusal(){
		let page = createTemporaryObject(pageComp, testCase.parent)
		AuthorizationController.systemUseNotificationText = "Authorized use only"
		AuthorizationController.systemUseNotificationAcknowledgmentRequired = true
		findChild(page, "LoginInput").text = "carol"
		findChild(page, "PasswordInput").text = "secret"

		page.refusalText = "Accept the notice above to sign in"
		findChild(page, "SystemUseNotificationCheckBox").checkState = Qt.Checked
		compare(page.refusalText, "")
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

	function test_refusalIsShownUntilTheNextAttempt(){
		let page = createTemporaryObject(pageComp, testCase.parent)
		let refusal = findChild(page, "SignInRefusalText")
		verify(!refusal.visible)

		findChild(page, "LoginInput").text = "carol"
		findChild(page, "PasswordInput").text = "wrong"
		AuthorizationController.loginFailed("Invalid login or password")
		tryVerify(function(){ return refusal.visible })
		compare(refusal.text, "Invalid login or password")
		compare(findChild(page, "PasswordInput").text, "")

		page.isAuthenticating = true
		tryVerify(function(){ return !refusal.visible })
	}
}
