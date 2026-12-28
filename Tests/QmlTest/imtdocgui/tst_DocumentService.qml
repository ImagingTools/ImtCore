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

			signal modelChanged(var changeSet)

			function setValue(key, value){
				documentModel[key] = value
				documentModel.modelChanged(null)
			}

			function toJson(){
				return JSON.stringify({"name": documentModel.name, "note": documentModel.note})
			}

			function createFromJson(json){
				let data = JSON.parse(json)
				documentModel.name = data.name
				documentModel.note = data.note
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
	}
}
