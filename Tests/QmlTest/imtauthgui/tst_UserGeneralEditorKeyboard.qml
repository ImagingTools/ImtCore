import QtQuick 2.12
import QtTest 1.12
import imtauthgui 1.0
import imtauthUsersSdl 1.0

TestCase {
	id: testCase

	name: "UserGeneralEditorKeyboard"
	when: windowShown

	Component {
		id: editorComp

		UserGeneralEditor {
			width: 800
			userData: UserData {}
		}
	}

	Component {
		id: policyComp

		PasswordPolicyController {}
	}

	function createEditor(){
		// TestCase itself is invisible, the editor needs a visible parent
		let editor = createTemporaryObject(editorComp, testCase.parent)
		waitForRendering(editor)
		return editor
	}

	function focusedField(editor){
		let fields = [editor.usernameInput, editor.nameInput, editor.mailInput, editor.passwordInput, editor.confirmPasswordInput]
		for (let i = 0; i < fields.length; i++){
			if (fields[i].controlItem && fields[i].controlItem.activeFocus)
				return fields[i].objectName
		}

		return "other"
	}

	// The fields used to be chained in a ring: Tab from the e-mail went back to the user name
	function test_tabGoesThroughTheFieldsInOrder(){
		let editor = createEditor()
		verify(editor.passwordInput.visible, "a new user shows the password fields")
		editor.usernameInput.forceActiveFocus()
		let order = [focusedField(editor)]
		for (let i = 0; i < 4; i++){
			keyClick(Qt.Key_Tab)
			order.push(focusedField(editor))
		}

		compare(order, [editor.usernameInput.objectName, editor.nameInput.objectName, editor.mailInput.objectName,
			editor.passwordInput.objectName, editor.confirmPasswordInput.objectName])
	}

	// Told only where an administrator sets the password of somebody else, not at a self-registration
	function test_temporaryPasswordIsToldToTheAdministrator(){
		let editor = createEditor()
		let policy = createTemporaryObject(policyComp, testCase)
		editor.passwordPolicy = policy
		let hint = findChild(editor, "AssignedPasswordHint")
		verify(hint !== null)
		policy.applyPolicy({"minLength": 8, "maxLength": 0, "historyDepth": 0, "requireLowercase": false, "requireUppercase": false,
				"requireDigit": false, "requireSpecialChar": false, "rejectLoginAsPassword": false, "blocklistUsed": false,
				"assignedPasswordTemporary": true, "temporaryPasswordLifetime": 7})
		verify(!hint.visible)

		editor.isPasswordAssigned = true
		verify(hint.visible)
		verify(hint.text.indexOf("7") >= 0)
	}

	// The organization did not create the account: it changes the roles and groups, also of a user without an e-mail
	function test_accountOfAnotherCreatorIsReadOnly(){
		let editor = createEditor()
		verify(!editor.inputsAcceptable(), "a new user needs all fields")
		editor.userData.m_accountReadOnly = true
		let inputs = [editor.usernameInput, editor.nameInput, editor.mailInput]
		for (let i = 0; i < inputs.length; i++){
			verify(inputs[i].readOnly)
			verify(inputs[i].controlItem.readOnly)
		}

		verify(findChild(editor, "AccountReadOnlyHint").visible)
		verify(editor.inputsAcceptable())
	}

	function test_accountStateIsReadOnlyThroughAProduct_data(){
		return [
			{tag: "own session", readOnly: false},
			{tag: "through a connected product", readOnly: true}
		]
	}

	// The server ignored the state sent through a connected product: the superuser saw a disabled account that still could sign in
	function test_accountStateIsReadOnlyThroughAProduct(data){
		let previousSuperuser = AuthorizationController.userTokenProvider.isSuperuser
		AuthorizationController.userTokenProvider.isSuperuser = true

		let editor = createEditor()
		editor.showAccountEnabled = true
		editor.userData.m_enabled = true
		editor.userData.m_accountStateReadOnly = data.readOnly
		editor.userData.emplaceAccountLock()
		editor.userData.m_accountLock.m_locked = true
		editor.userData.m_accountLock.m_remainingSecs = 600
		editor.updateGui()

		let enabledSwitch = findChild(editor, "AccountEnabledSwitch")
		verify(enabledSwitch.visible, "the state is shown")
		compare(enabledSwitch.readOnly, data.readOnly)
		verify(findChild(editor, "AccountLockBanner").visible)
		compare(findChild(editor, "UnlockAccountButton").visible, !data.readOnly)

		enabledSwitch.checked = false
		editor.updateModel()
		compare(editor.userData.m_enabled, data.readOnly)

		AuthorizationController.userTokenProvider.isSuperuser = previousSuperuser
	}

	function test_typingAfterTabGoesIntoTheField(){
		let editor = createEditor()
		editor.usernameInput.forceActiveFocus()
		keyClick(Qt.Key_Tab)
		keyClick(Qt.Key_J)
		compare(editor.nameInput.controlItem.text, "j")
	}
}
