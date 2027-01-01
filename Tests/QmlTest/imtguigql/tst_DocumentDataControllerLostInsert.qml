import QtQuick 2.12
import QtTest 1.12
import com.imtcore.imtqml 1.0
import imtguigql 1.0
import imtqmltest 1.0
import imtbaseComplexCollectionFilterSdl 1.0

// A new document whose answer was lost can be saved again: the server is asked whether it has stored it
TestCase {
	id: testCase

	name: "DocumentDataControllerLostInsert"

	Component {
		id: controllerComp

		GqlRequestDocumentDataController {
			id: controller

			property int errorCount: 0
			property int savedCount: 0
			property var steps: []

			documentId: "d1"
			typeId: "Text"
			gqlGetCommandId: "TextItem"
			gqlUpdateCommandId: "TextUpdate"
			gqlAddCommandId: "TextAdd"

			documentModelComp: Component {
				TextFilter {}
			}

			onError: controller.errorCount++
			onSaveSent: controller.steps.push("sent")
			onSaveAnswered: controller.steps.push("answered")
			onSaved: {
				controller.steps.push("saved")
				controller.savedCount++
			}
		}
	}

	function init(){
		GqlTestTransport.reset()
	}

	function commandCount(commandId){
		return GqlTestTransport.requestedCommands().filter(function(id){ return id === commandId }).length
	}

	function newController(){
		let controller = createTemporaryObject(controllerComp, testCase)
		controller.createDocumentModel()
		controller.documentModel.m_text = "mine"

		// The server may have stored the document, its answer did not come
		GqlTestTransport.queueStatus("TextAdd", 500)
		controller.insertDocument()
		tryCompare(controller, "errorCount", 1)

		return controller
	}

	function test_aStoredNewDocumentIsSavedAsAnUpdate(){
		let controller = newController()

		controller.documentModel.m_text = "mine and more"
		GqlTestTransport.queueResponse("TextItem", '{"data":{"TextItem":{"text":"mine"}}}')
		GqlTestTransport.queueResponse("TextUpdate", '{"data":{"TextUpdate":{"id":"d1"}}}')
		controller.insertDocument()
		tryCompare(controller, "savedCount", 1)
		compare(commandCount("TextAdd"), 1)
	}

	// The sending is told when it happens: not while the server is asked
	function test_theStepsOfASaveAreTold(){
		let controller = newController()
		controller.steps = []

		GqlTestTransport.queueResponse("TextItem", '{"data":{"TextItem":{"text":"mine"}}}')
		GqlTestTransport.queueResponse("TextUpdate", '{"data":{"TextUpdate":{"id":"d1"}}}')
		controller.insertDocument()
		compare(controller.steps, [])
		tryCompare(controller, "savedCount", 1)
		compare(controller.steps, ["sent", "answered", "saved"])
	}

	function test_aFailedQuestionIsAskedAgain(){
		let controller = newController()

		// The document is stored, but the server could not read it just now
		GqlTestTransport.queueResponse("TextItem", '{"errors":[{"message":"The database is busy","extensions":{"type":"Warning"}}]}')
		GqlTestTransport.queueResponse("TextAdd", '{"errors":[{"message":"Object already exists","extensions":{"type":"Warning"}}]}')
		controller.insertDocument()
		tryCompare(controller, "errorCount", 2)
		compare(controller.savedCount, 0)

		GqlTestTransport.queueResponse("TextItem", '{"data":{"TextItem":{"text":"mine"}}}')
		GqlTestTransport.queueResponse("TextUpdate", '{"data":{"TextUpdate":{"id":"d1"}}}')
		controller.insertDocument()
		tryCompare(controller, "savedCount", 1)
		compare(commandCount("TextUpdate"), 1)
	}

	function test_aNewDocumentThatWasNotStoredIsInsertedAgain(){
		let controller = newController()

		GqlTestTransport.queueResponse("TextItem", '{"errors":[{"message":"Document does not exists"}]}')
		GqlTestTransport.queueResponse("TextAdd", '{"data":{"TextAdd":{"id":"d1"}}}')
		controller.insertDocument()
		tryCompare(controller, "savedCount", 1)
		compare(commandCount("TextAdd"), 2)
	}
}
