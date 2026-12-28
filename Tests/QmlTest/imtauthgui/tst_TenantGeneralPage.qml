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
			property string m_icon: ""
		}
	}

	// Answers a picked image when the test says so
	Component {
		id: apiClientComp

		QtObject {
			id: apiClient

			property var requests: []

			function fetchIconPreview(documentId, image, callback){
				apiClient.requests.push({"documentId": documentId, "image": image, "callback": callback})
			}
		}
	}

	// A green PNG image of 2 x 2 pixels
	readonly property string iconData: "iVBORw0KGgoAAAANSUhEUgAAAAIAAAACCAYAAABytg0kAAAAEElEQVR4nGNg2MDwH4xhDAA4FAa9HJp6OQAAAABJRU5ErkJggg=="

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

	function createIconPage(isNewTenant, icon){
		let page = createTemporaryObject(pageComp, testCase.parent, {
			"stateManager": createTemporaryObject(stateManagerComp, testCase, {"isNewTenant": isNewTenant}),
			"model": createTemporaryObject(modelComp, testCase, {"m_id": isNewTenant ? "" : "t1", "m_name": "Beta", "m_icon": icon}),
			"apiClient": createTemporaryObject(apiClientComp, testCase),
			"documentId": "document"
		})
		page.updateGui()
		return page
	}

	// The picked image is shown as the server cuts it, and stored with the other fields of the form
	function test_thePickedImageIsAChangeOfTheForm(){
		let page = createIconPage(false, "")
		let preview = input(page, "IconPreview")
		verify(!preview.hasIcon, "The organization shows its initials")
		verify(!page.hasUnsavedChanges)
		verify(!input(page, "RemoveIconButton").visible, "There is nothing to remove")

		page.takeIconFromImage("picked")
		compare(page.apiClient.requests.length, 1)
		compare(page.apiClient.requests[0].documentId, "document")
		compare(page.apiClient.requests[0].image, "picked")
		verify(!input(page, "ChooseIconButton").enabled, "One image at a time")
		page.takeIconFromImage("second")
		compare(page.apiClient.requests.length, 1)

		page.apiClient.requests[0].callback(testCase.iconData, "")
		compare(preview.icon, testCase.iconData)
		verify(preview.hasIcon)
		compare(preview.radius, preview.width / 2, "The mark is a circle")
		tryCompare(findChild(preview, "OrganizationIcon"), "status", Image.Ready)
		verify(input(page, "ChooseIconButton").enabled)
		verify(page.hasUnsavedChanges)
		compare(page.model.m_icon, "", "It is saved with the form, not at once")

		page.updateModel()
		compare(page.model.m_icon, testCase.iconData)
		page.setCommandInProgress(true)
		verify(!input(page, "ChooseIconButton").enabled)
		page.setCommandInProgress(false)
		verify(!page.hasUnsavedChanges)
	}

	function test_theIconIsRemovedAndDiscarded(){
		let page = createIconPage(false, testCase.iconData)
		let preview = input(page, "IconPreview")
		verify(preview.hasIcon)
		verify(!page.hasUnsavedChanges)

		input(page, "RemoveIconButton").clicked()
		verify(!preview.hasIcon)
		verify(page.hasUnsavedChanges)

		page.discardChanges()
		compare(preview.icon, testCase.iconData)
		verify(!page.hasUnsavedChanges)

		input(page, "RemoveIconButton").clicked()
		page.updateModel()
		compare(page.model.m_icon, "")
	}

	// A refused image keeps the icon
	function test_aRefusedImageChangesNothing(){
		let page = createIconPage(false, testCase.iconData)
		page.takeIconFromImage("no image")
		page.apiClient.requests[0].callback("", "The file is not a PNG or JPEG image")
		compare(input(page, "IconPreview").icon, testCase.iconData)
		verify(!page.hasUnsavedChanges)
		verify(input(page, "ChooseIconButton").enabled)
	}

	// The model of a new organization takes the icon at once, as its other fields
	function test_aNewOrganizationTakesTheIconAtOnce(){
		let page = createIconPage(true, "")
		page.takeIconFromImage("picked")
		page.apiClient.requests[0].callback(testCase.iconData, "")
		compare(page.model.m_icon, testCase.iconData)
		page.updateGui()
		compare(input(page, "IconPreview").icon, testCase.iconData)
	}

	// The icon goes with the name: who may not change the name only sees it
	function test_withoutTheRightTheIconIsOnlyShown(){
		let page = createIconPage(false, testCase.iconData)
		page.stateManager.canChangeOrganizationName = false
		verify(input(page, "IconPreview").visible)
		verify(!input(page, "ChooseIconButton").visible)
		verify(!input(page, "RemoveIconButton").visible)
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
}
