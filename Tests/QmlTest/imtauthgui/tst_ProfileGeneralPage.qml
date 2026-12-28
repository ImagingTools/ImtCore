import QtQuick 2.12
import QtTest 1.12
import com.imtcore.imtqml 1.0
import imtcontrols 1.0
import imtauthgui 1.0
import imtauthProfileSdl 1.0

/// The own profile: what can be saved, the code of a new e-mail and the change of the password
Item {
	id: root
	width: 900
	height: 700

	Component {
		id: clientComp

		ProfileApiClient {
			id: client

			property var savedMails: []

			function setProfile(id, name, email) {
				client.savedMails = client.savedMails.concat([email])
			}
		}
	}

	Component {
		id: profileComp

		ProfileData {
			m_id: "carol"
			m_username: "carol"
			m_name: "Carol"
			m_systemId: ""
		}
	}

	Component {
		id: pageComp
		ProfileGeneralPage {}
	}

	DialogManagerView {
		id: dialogView
		anchors.fill: parent
	}

	TestCase {
		name: "ProfileGeneralPage"
		when: windowShown

		function initTestCase(){
			ModalDialogManager.activeView = dialogView
		}

		function cleanup(){
			while (ModalDialogManager.count > 0){
				ModalDialogManager.closeDialog()
			}
		}

		function createPage(email){
			let client = createTemporaryObject(clientComp, root)
			client.lastProfile = createTemporaryObject(profileComp, root, {"m_email": email})
			let page = createTemporaryObject(pageComp, root, {"apiClient": client})
			let mailInput = findChild(page, "EmailInput")
			tryVerify(function(){ return mailInput.controlItem !== null && mailInput.controlItem.text === email })
			return page
		}

		function test_onlyValidDataIsSaved(){
			let page = createPage("carol@example.test")
			let nameInput = findChild(page, "NameInput")
			let mailInput = findChild(page, "EmailInput")
			verify(!page.canSave, "nothing is changed yet")

			nameInput.text = ""
			tryVerify(function(){ return nameInput.errorShown })
			verify(!page.canSave)

			nameInput.text = "Caroline"
			tryVerify(function(){ return page.canSave })

			mailInput.text = "carol@example"
			tryVerify(function(){ return !page.canSave })
			page.save()
			compare(page.apiClient.savedMails.length, 0)

			mailInput.text = "caroline@example.test"
			tryVerify(function(){ return page.canSave })
			page.save()
			compare(page.apiClient.savedMails, ["caroline@example.test"])
		}

		function test_accountWithoutEmailChangesItsName(){
			let page = createPage("")
			verify(!findChild(page, "EmailInput").errorShown, "an untouched field is not red")

			findChild(page, "NameInput").text = "Caroline"
			tryVerify(function(){ return page.canSave })
		}

		// A mistyped code is asked again and does not need a new letter
		function test_refusedCodeIsAskedAgain(){
			let page = createPage("carol@example.test")
			findChild(page, "EmailInput").text = "caroline@example.test"
			tryVerify(function(){ return page.canSave })
			page.save()

			page.apiClient.emailConfirmationRequired()
			tryCompare(ModalDialogManager, "count", 1)
			verify(ModalDialogManager.topItem.message.indexOf("caroline@example.test") >= 0, "the dialog names the address")
			ModalDialogManager.closeDialog()

			page.apiClient.emailChangeRefused("Wrong code")
			tryCompare(ModalDialogManager, "count", 1)
			compare(ModalDialogManager.topItem.message, "Wrong code")
		}

		function test_changeOfThePasswordTakesTheFocus(){
			let page = createPage("carol@example.test")
			let changeButton = findChild(page, "ChangeButton")
			tryVerify(function(){ return changeButton.visible })
			changeButton.clicked()

			let currentPassword = findChild(page, "CurrentPasswordInput")
			tryVerify(function(){ return currentPassword.controlItem.activeFocus })

			findChild(page, "NewPasswordInput").text = "first"
			let confirmPassword = findChild(page, "ConfirmPasswordInput")
			verify(!confirmPassword.errorShown, "nothing is repeated yet")
			confirmPassword.text = "second"
			tryVerify(function(){ return confirmPassword.errorShown })

			findChild(page, "CancelButton").clicked()
			tryVerify(function(){ return !currentPassword.visible })
			tryVerify(function(){ return changeButton.activeFocus })
			compare(currentPassword.text, "")
		}
	}
}
