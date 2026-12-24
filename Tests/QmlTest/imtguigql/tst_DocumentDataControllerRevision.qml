import QtQuick 2.12
import QtTest 1.12
import com.imtcore.imtqml 1.0
import imtguigql 1.0
import imtqmltest 1.0
import imtbaseComplexCollectionFilterSdl 1.0

// The revision of an open document: it is sent with the save, so that the server refuses an outdated one,
// and a document without unsaved changes is read again when another user has changed it
TestCase {
	id: testCase

	name: "DocumentDataControllerRevision"

	Component {
		id: controllerComp

		GqlRequestDocumentDataController {
			id: controller

			property int errorCount: 0
			property int savedCount: 0

			documentId: "d1"
			typeId: "Text"
			gqlGetCommandId: "TextItem"
			gqlUpdateCommandId: "TextUpdate"
			gqlAddCommandId: "TextAdd"

			documentModelComp: Component {
				TextFilter {}
			}

			onError: controller.errorCount++
			onSaved: controller.savedCount++
		}
	}

	function init(){
		GqlTestTransport.reset()
	}

	function openedController(){
		let controller = createTemporaryObject(controllerComp, testCase)
		GqlTestTransport.queueResponse("TextItem", '{"data":{"TextItem":{"text":"first","sourceRevision":"1.1"}}}')
		controller.updateDocumentModel()
		tryVerify(function(){ return controller.documentModel !== null })
		compare(controller.documentModel.m_text, "first")
		compare(controller.sourceRevision, "1.1")

		return controller
	}

	function test_theSaveTellsTheRevision(){
		let controller = openedController()

		GqlTestTransport.queueResponse("TextUpdate", '{"data":{"TextUpdate":{"id":"d1","sourceRevision":"2.2"}}}')
		controller.saveDocument()
		tryCompare(controller, "savedCount", 1)
		compare(GqlTestTransport.parseLastRequest().params.input.sourceRevision, "1.1")
		compare(controller.sourceRevision, "2.2")

		GqlTestTransport.queueResponse("TextUpdate", '{"data":{"TextUpdate":{"id":"d1","sourceRevision":"3.3"}}}')
		controller.saveDocument()
		tryCompare(controller, "savedCount", 2)
		compare(GqlTestTransport.parseLastRequest().params.input.sourceRevision, "2.2")
	}

	function test_aServerWithoutRevisionsIsNotAsked(){
		let controller = createTemporaryObject(controllerComp, testCase)
		GqlTestTransport.queueResponse("TextItem", '{"data":{"TextItem":{"text":"first"}}}')
		controller.updateDocumentModel()
		tryVerify(function(){ return controller.documentModel !== null })

		GqlTestTransport.queueResponse("TextUpdate", '{"data":{"TextUpdate":{"id":"d1"}}}')
		controller.saveDocument()
		tryCompare(controller, "savedCount", 1)
		verify(GqlTestTransport.parseLastRequest().params.input.sourceRevision === undefined)

		controller.followSourceRevision("2.2")
		compare(GqlTestTransport.requestCount, 2)
	}

	function test_anUnchangedDocumentIsReadAgain(){
		let controller = openedController()

		controller.followSourceRevision("1.1")
		compare(GqlTestTransport.requestCount, 1)

		GqlTestTransport.queueResponse("TextItem", '{"data":{"TextItem":{"text":"second","sourceRevision":"2.2"}}}')
		controller.followSourceRevision("2.2")
		tryCompare(controller, "sourceRevision", "2.2")
		compare(controller.documentModel.m_text, "second")
	}

	function test_unsavedChangesAreKept(){
		let controller = openedController()

		controller.isModelChanged = true
		controller.followSourceRevision("2.2")
		compare(GqlTestTransport.requestCount, 1)

		// Changed while the new state is on its way
		controller.isModelChanged = false
		GqlTestTransport.queueDelay("TextItem", 200)
		GqlTestTransport.queueResponse("TextItem", '{"data":{"TextItem":{"text":"second","sourceRevision":"2.2"}}}')
		controller.followSourceRevision("2.2")
		controller.isModelChanged = true
		wait(500)
		compare(controller.documentModel.m_text, "first")
		compare(controller.sourceRevision, "1.1")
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

	function test_aStoredNewDocumentIsNotInsertedAgain(){
		let controller = newController()

		GqlTestTransport.queueResponse("TextItem", '{"data":{"TextItem":{"text":"mine","sourceRevision":"1.1"}}}')
		controller.insertDocument()
		tryCompare(controller, "savedCount", 1)
		compare(commandCount("TextAdd"), 1)
		compare(controller.sourceRevision, "1.1")
	}

	function test_aChangeAfterALostInsertIsSavedAsAnUpdate(){
		let controller = newController()

		controller.documentModel.m_text = "mine and more"
		GqlTestTransport.queueResponse("TextItem", '{"data":{"TextItem":{"text":"mine","sourceRevision":"1.1"}}}')
		GqlTestTransport.queueResponse("TextUpdate", '{"data":{"TextUpdate":{"id":"d1","sourceRevision":"2.2"}}}')
		controller.insertDocument()
		tryCompare(controller, "savedCount", 1)
		compare(commandCount("TextAdd"), 1)
		compare(GqlTestTransport.parseLastRequest().params.input.sourceRevision, "1.1")
	}

	function test_aNewDocumentThatWasNotStoredIsInsertedAgain(){
		let controller = newController()

		GqlTestTransport.queueResponse("TextItem", '{"errors":[{"message":"Document does not exists"}]}')
		GqlTestTransport.queueResponse("TextAdd", '{"data":{"TextAdd":{"id":"d1","sourceRevision":"1.1"}}}')
		controller.insertDocument()
		tryCompare(controller, "savedCount", 1)
		compare(commandCount("TextAdd"), 2)
	}

	function test_emptyValuesMayBeLeftOut(){
		let controller = createTemporaryObject(controllerComp, testCase)
		verify(controller.isSameContent({"a": "1", "b": "", "c": []}, {"__typename": "T", "a": "1"}))
		verify(controller.isSameContent({"list": [{"a": 1}]}, {"list": [{"a": 1, "b": null}]}))
		verify(!controller.isSameContent({"a": "1", "b": false}, {"a": "1"}))
		verify(!controller.isSameContent({"list": ["1", "2"]}, {"list": ["1"]}))
	}

	function test_aLostUpdateIsRecognized(){
		let controller = openedController()

		controller.documentModel.m_text = "mine"
		GqlTestTransport.queueStatus("TextUpdate", 500)
		controller.saveDocument()
		tryCompare(controller, "errorCount", 1)

		GqlTestTransport.queueResponse("TextItem", '{"data":{"TextItem":{"text":"mine","sourceRevision":"2.2"}}}')
		controller.saveDocument()
		tryCompare(controller, "savedCount", 1)
		compare(commandCount("TextUpdate"), 1)
		compare(controller.sourceRevision, "2.2")
	}

	function test_aChangeOfAnotherUserIsNotTakenForTheLostUpdate(){
		let controller = openedController()

		controller.documentModel.m_text = "mine"
		GqlTestTransport.queueStatus("TextUpdate", 500)
		controller.saveDocument()
		tryCompare(controller, "errorCount", 1)

		GqlTestTransport.queueResponse("TextItem", '{"data":{"TextItem":{"text":"theirs","sourceRevision":"2.2"}}}')
		GqlTestTransport.queueResponse("TextUpdate", '{"errors":[{"message":"The document was changed in the meantime"}]}')
		controller.saveDocument()
		tryCompare(controller, "errorCount", 2)
		compare(GqlTestTransport.parseLastRequest().params.input.sourceRevision, "1.1")
		compare(controller.savedCount, 0)
	}

	function test_aFailedFollowingIsSilent(){
		let controller = openedController()

		GqlTestTransport.queueResponse("TextItem", '{"errors":[{"message":"Document does not exists"}]}')
		controller.followSourceRevision("2.2")
		tryCompare(GqlTestTransport, "requestCount", 2)
		wait(100)
		compare(controller.errorCount, 0)
		compare(controller.documentModel.m_text, "first")
	}
}
