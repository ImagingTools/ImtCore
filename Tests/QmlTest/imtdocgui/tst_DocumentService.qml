import QtQuick 2.12
import QtTest 1.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0
import imtgui 1.0
import imtdocgui 1.0

// Unsaved changes of a document that cannot be saved yet are not lost without a question
Item {
	id: root

	width: 300
	height: 200

	Component {
		id: modelComp

		QtObject {
			id: documentModel

			property string name: ""
			property string note: ""
			property string state: ""

			signal modelChanged(var changeSet)

			function setValue(key, value){
				documentModel[key] = value
				documentModel.modelChanged(null)
			}

			function toJson(){
				return JSON.stringify({"name": documentModel.name, "note": documentModel.note, "state": documentModel.state})
			}

			function createFromJson(json){
				let data = JSON.parse(json)
				documentModel.name = data.name
				documentModel.note = data.note
				documentModel.state = data.state
				return true
			}
		}
	}

	Component {
		id: dataControllerComp

		DocumentDataController {
			documentModelComp: modelComp
		}
	}

	// Answers when the test says so, as a server does. Like the orders of ProLife it changes the model after a save
	Component {
		id: serverControllerComp

		DocumentDataController {
			id: serverController

			documentModelComp: modelComp

			function insertDocument(){
				root.savingController = serverController
				if (!root.isSendingDelayed){
					serverController.saveSent()
				}
			}

			function saveDocument(){
				root.savingController = serverController
				serverController.saveSent()
			}

			onSaved: {
				serverController.documentModel.setValue("state", "stored")
			}
		}
	}

	// A data controller of a product that does not tell about the answer
	Component {
		id: simpleControllerComp

		QtObject {
			property string documentId: ""
			property string documentName: ""
			property string typeId: ""
			property Component documentModelComp: modelComp
			property var documentModel: null

			signal saved(string id, string name)
			signal error(string message, string type)
			signal modelChanged()

			onDocumentModelChanged: {
				modelChanged()
			}

			function getDocumentId(){
				return documentId
			}

			function getDocumentName(){
				return documentName
			}

			function createDocumentModel(){
				documentModel = documentModelComp.createObject(this)
			}

			function insertDocument(){
				saved(documentId, documentName)
			}

			function saveDocument(){
				saved(documentId, documentName)
			}
		}
	}

	Component {
		id: validatorComp

		DocumentValidator {
			function isValid(data){
				data.message = "Name is missing"
				return documentModel !== null && documentModel.name !== ""
			}
		}
	}

	Component {
		id: viewComp

		ViewBase {
			commandsController: CommandsController {
				property var enabledCommands: ({})

				function setCommandIsEnabled(commandId, isEnabled){
					enabledCommands[commandId] = isEnabled
				}
			}
		}
	}

	DocumentService {
		id: documentService

		onTryCloseDirtyDocument: {
			root.closeCallbacks.push(callback)
		}

		onDocumentSavingFailed: {
			root.failures.push(message)
		}
	}

	property var closeCallbacks: []
	property var failures: []
	property var savingController: null
	// The data controller asks the server before it sends, as after a lost answer
	property bool isSendingDelayed: false

	Component {
		id: workspaceComp

		SingleDocumentWorkspaceView {
			documentManager: documentService
		}
	}

	TestCase {
		id: testCase

		name: "DocumentService"

		property string documentId: ""
		property var model: null
		property var view: null

		function initTestCase(){
			documentService.registerDocumentView("Item", viewComp)
			documentService.registerDocumentDataController("Item", dataControllerComp)
			documentService.registerDocumentValidator("Item", validatorComp)
		}

		function init(){
			root.closeCallbacks = []
			root.failures = []
			root.savingController = null
			root.isSendingDelayed = false
			openNewDocument()
		}

		// The document of the test, with another data controller if one is given
		function openNewDocument(controllerComp){
			if (controllerComp){
				cleanup()
			}
			documentService.registerDocumentDataController("Item", controllerComp ? controllerComp : dataControllerComp)
			verify(documentService.insertNewDocument("Item", ""))
			testCase.documentId = documentService.getOpenedDocumentIds()[0]
			testCase.view = viewComp.createObject(root)
			documentService.setupDocumentView(testCase.documentId, testCase.view)
			testCase.documentId = documentService.getOpenedDocumentIds()[0]
			testCase.model = documentService.getDocumentDataById(testCase.documentId).documentDataController.documentModel
		}

		function cleanup(){
			documentService.closeAllDocuments()
			testCase.view.destroy()
		}

		function saveIsEnabled(){
			return testCase.view.commandsController.enabledCommands["Save"] === true
		}

		function test_untouchedDocumentClosesWithoutAQuestion(){
			documentService.closeDocument(testCase.documentId)

			compare(root.closeCallbacks.length, 0)
			compare(documentService.getOpenedDocumentIds().length, 0)
		}

		function test_invalidChangesAreUnsavedOnes(){
			testCase.model.setValue("note", "typed")

			verify(documentService.documentIsDirty(testCase.documentId))
			verify(!saveIsEnabled(), "It cannot be saved yet")

			documentService.closeDocument(testCase.documentId)

			compare(root.closeCallbacks.length, 1, "The user is asked")
			compare(documentService.getOpenedDocumentIds().length, 1)

			root.closeCallbacks[0](false)
			compare(documentService.getOpenedDocumentIds().length, 0)
		}

		function test_saveFollowsTheValidity(){
			testCase.model.setValue("note", "typed")
			testCase.model.setValue("name", "named")
			verify(saveIsEnabled())

			testCase.model.setValue("name", "")
			verify(!saveIsEnabled())
			verify(documentService.documentIsDirty(testCase.documentId))
		}

		// "Save" answered for an invalid document: the reason is told, and a later save does not close it
		function test_refusedSaveKeepsTheDocumentOpen(){
			testCase.model.setValue("note", "typed")
			documentService.closeDocument(testCase.documentId)
			root.closeCallbacks[0](true)

			compare(root.failures, ["Name is missing"])

			testCase.model.setValue("name", "named")
			documentService.saveDocument(testCase.documentId)

			compare(documentService.getOpenedDocumentIds().length, 1)
			verify(!documentService.documentIsDirty(testCase.documentId))
		}

		function answerSave(){
			root.savingController.saveAnswered()
			root.savingController.saved(testCase.documentId, "")
		}

		// On a slow connection the user goes on typing before the server has answered
		function test_changesDuringASaveStayUnsaved(){
			openNewDocument(serverControllerComp)
			testCase.model.setValue("name", "sent")
			documentService.saveDocument(testCase.documentId)
			verify(root.savingController !== null)
			testCase.model.setValue("name", "sent and more")
			answerSave()

			verify(documentService.documentIsDirty(testCase.documentId))
			verify(saveIsEnabled())
			documentService.closeDocument(testCase.documentId)
			compare(root.closeCallbacks.length, 1, "The user is asked")

			documentService.saveDocument(testCase.documentId)
			answerSave()
			verify(!documentService.documentIsDirty(testCase.documentId))
			verify(!saveIsEnabled())
		}

		// The workspace has a word in the commands too
		function test_workspaceKeepsSaveForNewChanges(){
			openNewDocument(serverControllerComp)
			let workspace = createTemporaryObject(workspaceComp, root)
			verify(workspace)
			testCase.model.setValue("name", "sent")
			documentService.saveDocument(testCase.documentId)
			testCase.model.setValue("name", "sent and more")
			answerSave()
			verify(saveIsEnabled())

			documentService.saveDocument(testCase.documentId)
			answerSave()
			verify(!saveIsEnabled())
		}

		// "Save and close", more text before the answer, "Cancel": the next plain Save must not close the document
		function test_canceledClosingIsOver(){
			openNewDocument(serverControllerComp)
			testCase.model.setValue("name", "sent")
			documentService.closeDocument(testCase.documentId)
			root.closeCallbacks[0](true)
			testCase.model.setValue("name", "sent and more")
			answerSave()
			compare(root.closeCallbacks.length, 2, "The user is asked again")
			root.closeCallbacks[1](undefined)

			documentService.saveDocument(testCase.documentId)
			answerSave()
			compare(documentService.getOpenedDocumentIds().length, 1)
			verify(!documentService.documentIsDirty(testCase.documentId))
		}

		function test_unchangedDocumentIsClosedByItsSave(){
			openNewDocument(serverControllerComp)
			testCase.model.setValue("name", "sent")
			documentService.closeDocument(testCase.documentId)
			root.closeCallbacks[0](true)
			answerSave()
			compare(root.closeCallbacks.length, 1)
			compare(documentService.getOpenedDocumentIds().length, 0)
		}

		// What is typed while the data controller asks the server is sent too
		function test_changesBeforeALateSendingAreSaved(){
			openNewDocument(serverControllerComp)
			root.isSendingDelayed = true
			testCase.model.setValue("name", "first")
			documentService.saveDocument(testCase.documentId)
			testCase.model.setValue("name", "second")
			root.savingController.saveSent()
			answerSave()
			verify(!documentService.documentIsDirty(testCase.documentId))
		}

		function test_changesOfTheDataControllerAfterASaveAreSaved(){
			openNewDocument(serverControllerComp)
			testCase.model.setValue("name", "sent")
			documentService.saveDocument(testCase.documentId)
			answerSave()

			compare(testCase.model.state, "stored")
			verify(!documentService.documentIsDirty(testCase.documentId))
			verify(!saveIsEnabled())
		}

		function test_changesTakenBackDuringASaveAreSaved(){
			openNewDocument(serverControllerComp)
			testCase.model.setValue("name", "sent")
			documentService.saveDocument(testCase.documentId)
			testCase.model.setValue("name", "sent and more")
			testCase.model.setValue("name", "sent")
			answerSave()

			verify(!documentService.documentIsDirty(testCase.documentId))
		}

		function test_dataControllerWithoutTheAnswerSignal(){
			openNewDocument(simpleControllerComp)
			testCase.model.setValue("name", "named")
			documentService.saveDocument(testCase.documentId)

			verify(!documentService.documentIsDirty(testCase.documentId))
		}
	}
}
