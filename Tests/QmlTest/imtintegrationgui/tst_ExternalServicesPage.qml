import QtQuick 2.12
import QtTest 1.12
import imtintegrationgui 1.0
import imtqmltest 1.0

TestCase {
	id: testCase

	name: "ExternalServicesPage"
	when: windowShown

	Component {
		id: pageComp

		ExternalServicesPage {
			width: 1100
			height: 900
			canEdit: true
		}
	}

	function init(){
		GqlTestTransport.reset()
	}

	function response(commandId, payload){
		let data = {}
		data[commandId] = payload

		return JSON.stringify({"data": data})
	}

	function service(fields){
		let result = {
			"id": "", "name": "", "description": "", "categoryId": "assistant", "website": "", "workModes": ["manual", "direct"], "workMode": "direct",
			"isCustom": false, "isEnabled": true, "isDefault": false, "isModelService": true, "isEndpointEditable": false, "endpoint": "", "modelId": "",
			"hasApiKey": false, "credentialHint": "", "updatedAt": ""
		}
		for (let key in fields){
			result[key] = fields[key]
		}

		return result
	}

	function queueServices(){
		GqlTestTransport.queueResponse("ExternalServicesGet", response("ExternalServicesGet", {
			"categories": [
				{"id": "generation", "name": "Generation", "isModelCategory": false, "workModes": ["manual"]},
				{"id": "assistant", "name": "Assistants", "isModelCategory": true, "workModes": ["manual", "direct"]}
			],
			"services": [
				service({"id": "suno", "name": "Suno", "categoryId": "generation", "workModes": ["manual", "local"], "workMode": "local", "isModelService": false}),
				service({"id": "claude", "name": "Claude", "modelId": "test-model", "hasApiKey": true, "isDefault": true}),
				service({"id": "own", "name": "Own server", "isCustom": true, "isEnabled": false, "isEndpointEditable": true, "endpoint": "https://server.test/v1/chat/completions"})
			]
		}))
	}

	function loadedPage(properties){
		queueServices()

		let page = createTemporaryObject(pageComp, testCase.parent, properties ? properties : {})
		// The provider replaces its list, the property has to be read again
		tryVerify(function(){ return page.provider.services.length === 3 }, 5000)

		return page
	}

	function lastInput(commandId){
		tryVerify(function(){ return GqlTestTransport.requestedCommands().indexOf(commandId) >= 0 }, 5000)

		let request = GqlTestTransport.parseLastRequest()
		verify(request.parsed, "server-side parser rejected: " + GqlTestTransport.lastRequestBody)
		compare(request.commandId, commandId)

		return request.params.input
	}

	function editorOf(page, serviceId){
		page.openService(serviceId)

		return findChild(page, "ExternalServiceEditor")
	}

	function test_widePageOpensTheFirstService(){
		let page = loadedPage()

		verify(!page.compact)
		compare(page.currentService.id, "suno")
		verify(findChild(page, "ExternalService_claude") !== null)
		compare(findChild(findChild(page, "ExternalService_claude"), "ExternalServiceState").text, "Connected \u00b7 test-model")
	}

	function test_narrowPageShowsTheListFirst(){
		let page = loadedPage({"width": 390})

		verify(page.compact)
		verify(!page.editorVisible)

		let editor = editorOf(page, "claude")
		verify(editor.visible)
		verify(findChild(editor, "ExternalServiceBack").visible)

		editor.closeRequested()
		verify(!page.editorVisible)
	}

	function test_onlyTheFieldsOfTheWorkModeAreShown(){
		let page = loadedPage()

		let editor = editorOf(page, "suno")
		verify(!findChild(editor, "ExternalServiceApiKey").visible)
		verify(!findChild(editor, "ExternalServiceModel").visible)
		verify(!findChild(editor, "ExternalServiceRemove").visible)

		editor = editorOf(page, "claude")
		verify(findChild(editor, "ExternalServiceApiKey").visible)
		verify(findChild(editor, "ExternalServiceModel").visible)
		verify(!findChild(editor, "ExternalServiceEndpoint").visible)
		compare(findChild(editor, "ExternalServiceApiKey").text, "")

		editor = editorOf(page, "own")
		verify(findChild(editor, "ExternalServiceEndpoint").visible)
		verify(findChild(editor, "ExternalServiceName").visible)
		verify(findChild(editor, "ExternalServiceRemove").visible)
	}

	function test_saveKeepsTheStoredKey(){
		let page = loadedPage()
		let editor = editorOf(page, "claude")
		findChild(editor, "ExternalServiceModel").text = "other-model"

		GqlTestTransport.queueResponse("ExternalServiceSave", response("ExternalServiceSave", {"success": true, "errorId": "", "id": "claude"}))
		queueServices()
		editor.saveRequested(editor.createService())
		tryVerify(function(){ return GqlTestTransport.requestedCommands().indexOf("ExternalServiceSave") >= 0 }, 5000)
		compare(editor.createService().apiKeyChange, "keep")
		tryCompare(page.provider, "saving", false, 5000)
		compare(editor.errorText, "")
	}

	function test_newKeyIsSentOnce(){
		let page = loadedPage()
		let editor = editorOf(page, "claude")
		findChild(editor, "ExternalServiceApiKey").text = " sk-new-key "

		GqlTestTransport.queueResponse("ExternalServiceSave", response("ExternalServiceSave", {"success": false, "errorId": "invalidApiKey", "id": ""}))
		editor.saveRequested(editor.createService())

		let input = lastInput("ExternalServiceSave")
		compare(input.id, "claude")
		compare(input.apiKeyChange, "set")
		compare(input.apiKey, "sk-new-key")
		compare(input.workMode, "direct")
		tryCompare(page.provider, "saving", false, 5000)
		verify(editor.errorText !== "")
	}

	function test_keyIsNotSentForAnotherWorkMode(){
		let page = loadedPage()
		let editor = editorOf(page, "claude")
		findChild(editor, "ExternalServiceApiKey").text = "sk-new-key"
		findChild(editor, "ExternalServiceWorkMode").currentIndex = 0

		compare(editor.workMode, "manual")
		compare(editor.createService().apiKey, "")
		compare(editor.createService().apiKeyChange, "keep")
	}

	function test_checkOffersTheModels(){
		let page = loadedPage()
		let editor = editorOf(page, "claude")

		GqlTestTransport.queueResponse("ExternalServiceCheck", response("ExternalServiceCheck", {"resultId": "connected", "models": ["test-model", "new-model"]}))
		editor.checkRequested(editor.createService())
		compare(lastInput("ExternalServiceCheck").id, "claude")
		tryCompare(editor, "checkSucceeded", true, 5000)

		let models = findChild(editor, "ExternalServiceModels")
		verify(models.visible)
		compare(models.currentIndex, 0)
		models.currentIndex = 1
		compare(findChild(editor, "ExternalServiceModel").text, "new-model")
	}

	function test_refusedKeyIsReported(){
		let page = loadedPage()
		let editor = editorOf(page, "claude")

		GqlTestTransport.queueResponse("ExternalServiceCheck", response("ExternalServiceCheck", {"resultId": "apiKeyRefused", "models": []}))
		editor.checkRequested(editor.createService())
		tryVerify(function(){ return editor.checkText !== "" }, 5000)
		verify(!editor.checkSucceeded)
		verify(!findChild(editor, "ExternalServiceModels").visible)
	}

	function test_newServiceOfTheOrganization(){
		let page = loadedPage()
		page.createService(page.provider.categories[0])

		let editor = findChild(page, "ExternalServiceEditor")
		verify(editor.isNew)
		findChild(editor, "ExternalServiceName").text = "Notes"
		GqlTestTransport.queueResponse("ExternalServiceSave", response("ExternalServiceSave", {"success": false, "errorId": "nameExists", "id": ""}))
		editor.saveRequested(editor.createService())

		let input = lastInput("ExternalServiceSave")
		compare(input.id, "")
		compare(input.name, "Notes")
		compare(input.categoryId, "generation")
		compare(input.workMode, "manual")
	}

	function test_changesAreNoticed(){
		let page = loadedPage()
		let editor = editorOf(page, "claude")

		verify(!editor.isChanged())
		findChild(editor, "ExternalServiceEnabled").checked = false
		verify(editor.isChanged())
	}

	function test_readOnlyWithoutPermission(){
		let page = loadedPage({"canEdit": false})
		let editor = editorOf(page, "claude")

		verify(!findChild(editor, "ExternalServiceSave").visible)
		verify(!findChild(editor, "ExternalServiceCheck").visible)
		verify(!findChild(page, "ExternalServiceAdd_assistant").visible)
	}

	function test_defaultServiceOfACategory(){
		let page = loadedPage()

		compare(page.provider.defaultServiceOf("assistant").id, "claude")
		compare(page.provider.defaultServiceOf("generation").id, "suno")
		compare(page.provider.defaultServiceOf("unknown"), null)
	}
}
