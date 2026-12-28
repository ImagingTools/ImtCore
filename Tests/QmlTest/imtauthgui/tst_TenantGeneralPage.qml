import QtQuick 2.12
import QtTest 1.12
import Acf 1.0
import imtcontrols 1.0
import imtgui 1.0
import imtauthgui 1.0

TestCase {
	id: testCase

	name: "TenantGeneralPage"
	when: windowShown

	// The rules of a new organization: everything may be filled in
	Component {
		id: stateManagerComp

		QtObject {
			property bool isNewTenant: true
			property bool canChangeOrganizationName: true
			property bool canChangeOrganizationDescription: true
			property bool canSwitchOrganizationActive: true
		}
	}

	Component {
		id: modelComp

		QtObject {
			property string m_id: ""
			property string m_name: ""
			property string m_description: ""
			property bool m_isActive: true
		}
	}

	Component {
		id: pageComp

		TenantGeneralPage {
			width: 800
			height: 600
		}
	}

	function createPage(){
		let page = createTemporaryObject(pageComp, testCase, {
			"stateManager": createTemporaryObject(stateManagerComp, testCase),
			"model": createTemporaryObject(modelComp, testCase)
		})
		page.updateGui()
		return page
	}

	function input(page, objectName){
		let item = findChild(page, objectName)
		verify(item !== null, objectName + " is found")
		return item
	}

	function test_theDeactivationIsAnnouncedUntilItIsRefused(){
		let page = createTemporaryObject(pageComp, testCase.parent, {
			"stateManager": createTemporaryObject(stateManagerComp, testCase, {"isNewTenant": false}),
			"model": createTemporaryObject(modelComp, testCase, {"m_id": "t1", "m_name": "Beta"}),
			"tenantData": createTemporaryObject(modelComp, testCase, {"m_id": "t1", "m_name": "Beta"})
		})
		page.updateGui()

		page.__deactivate()
		compare(AuthorizationController.organizationClosedByUser, "t1")
		verify(AuthorizationController.__closedByUserMessage.indexOf("Beta") >= 0)

		// The answer shows the organization again
		page.model.m_isActive = true
		page.updateGui()
		compare(AuthorizationController.organizationClosedByUser, "")
		compare(AuthorizationController.__closedByUserMessage, "")
	}

	// After the save the focus goes back to the field, not on to the next button of the dialog
	function test_theFocusComesBackToTheEditedFieldAfterTheSave(){
		let page = createTemporaryObject(pageComp, testCase.parent, {
			"stateManager": createTemporaryObject(stateManagerComp, testCase, {"isNewTenant": false}),
			"model": createTemporaryObject(modelComp, testCase, {"m_id": "t1", "m_name": "Beta", "m_description": "Old"})
		})
		page.updateGui()
		let descriptionInput = input(page, "DescriptionInput")
		descriptionInput.text = "New"
		verify(page.hasUnsavedChanges)
		descriptionInput.editingFinished()

		// The save button had the focus
		page.forceActiveFocus()
		page.setCommandInProgress(true)
		page.model.m_description = "New"
		page.setCommandInProgress(false)
		verify(!page.hasUnsavedChanges)
		tryVerify(function(){ return descriptionInput.controlItem.activeFocus }, 2000, "The edited field has the focus again")
	}

	// "ab" is saved, "abc" is typed anew: the equal text ends the changes for a moment
	function test_typingTheSavedNameKeepsTheTypedText(){
		let page = createTemporaryObject(pageComp, testCase.parent, {
			"stateManager": createTemporaryObject(stateManagerComp, testCase, {"isNewTenant": false}),
			"model": createTemporaryObject(modelComp, testCase, {"m_id": "t1", "m_name": "ab"})
		})
		page.updateGui()
		let nameInput = input(page, "NameInput")
		nameInput.forceActiveFocus()
		tryVerify(function(){ return nameInput.controlItem.activeFocus })
		nameInput.text = ""
		nameInput.editingFinished()
		verify(page.hasUnsavedChanges)
		keyClick(Qt.Key_A)
		keyClick(Qt.Key_B)
		compare(nameInput.text, "ab")
		verify(!page.hasUnsavedChanges)
		keyClick(Qt.Key_C)
		compare(nameInput.text, "abc")
	}

	// The name is written to the new organization when the user goes on to the description; the answer to it
	// arrives while the description is typed and must not clear it
	function test_theAnswerToTheNameKeepsTheTypedDescription(){
		let page = createPage()
		let nameInput = input(page, "NameInput")
		let descriptionInput = input(page, "DescriptionInput")

		nameInput.text = "Alpha Labs"
		page.updateModel()
		compare(page.model.m_name, "Alpha Labs")

		descriptionInput.text = "Test organization"
		page.updateGui()
		compare(descriptionInput.text, "Test organization", "The typed description stays")
		compare(nameInput.text, "Alpha Labs")

		page.updateModel()
		compare(page.model.m_description, "Test organization", "The description is saved with the organization")
	}

	// A field the user did not touch shows what the model has now
	// A name is missing only in a form that shows the organization and can be filled in
	function test_theNameIsMissingOnlyWhereItCanBeFilledIn(){
		let stateManager = createTemporaryObject(stateManagerComp, testCase)
		let page = createTemporaryObject(pageComp, testCase, {"stateManager": stateManager})
		verify(!page.nameMissing, "the organization is not shown yet")

		page.model = createTemporaryObject(modelComp, testCase)
		tryVerify(function(){ return page.nameMissing })

		stateManager.isNewTenant = false
		stateManager.canChangeOrganizationName = false
		verify(!page.nameMissing, "the user may only read the name")
	}

	function test_anUntouchedFieldFollowsTheModel(){
		let page = createPage()
		let nameInput = input(page, "NameInput")

		page.model.m_name = "Filled in elsewhere"
		page.updateGui()
		compare(nameInput.text, "Filled in elsewhere")
	}

	// An organization is not saved without its name: the field shows why
	function test_anEmptyNameIsNotSaved(){
		let page = createTemporaryObject(pageComp, testCase.parent, {
			"stateManager": createTemporaryObject(stateManagerComp, testCase, {"isNewTenant": false}),
			"model": createTemporaryObject(modelComp, testCase, {"m_id": "t1", "m_name": "Beta", "m_description": "Old"})
		})
		page.updateGui()
		let nameInput = input(page, "NameInput")
		verify(!nameInput.errorShown, "No error before the user does anything")

		nameInput.text = "  "
		verify(page.nameMissing)
		verify(page.hasUnsavedChanges)
		page.save()

		compare(page.model.m_name, "Beta", "Nothing is written")
		verify(nameInput.errorShown, "The field says the name is required")
		compare(nameInput.errorText, "Enter the name of the organization")
		tryVerify(function(){ return nameInput.controlItem.activeFocus }, 2000, "The focus goes to the name")
	}

	// Leaving and removing are under the profile, as the dialog allows them; the buttons only ask the dialog
	function test_theDangerousActionsFollowTheDialog(){
		// Shown in the window: visible is the shown state of the rows
		let page = createTemporaryObject(pageComp, testCase.parent, {
			"stateManager": createTemporaryObject(stateManagerComp, testCase),
			"model": createTemporaryObject(modelComp, testCase)
		})
		page.updateGui()
		verify(!findChild(page, "DangerActionsHeader").visible, "Nothing to show without a right")

		page.canLeave = true
		verify(findChild(page, "DangerActionsHeader").visible)
		let leave = findChild(page, "LeaveOrganizationButton")
		let remove = findChild(page, "RemoveOrganizationButton")
		verify(leave !== null && remove !== null)
		verify(leave.visible)

		page.canRemove = true
		compare(remove.variant, "danger", "The removal cannot be undone")

		let leaveSpy = createTemporaryObject(spyComp, testCase, {"target": page, "signalName": "leaveRequested"})
		let removeSpy = createTemporaryObject(spyComp, testCase, {"target": page, "signalName": "removeRequested"})
		leave.clicked()
		remove.clicked()
		compare(leaveSpy.count, 1)
		compare(removeSpy.count, 1)

		page.dangerActionsBusy = true
		verify(!leave.enabled, "One action at a time")
		verify(!remove.enabled)
	}

	Component {
		id: spyComp

		SignalSpy {}
	}
}
