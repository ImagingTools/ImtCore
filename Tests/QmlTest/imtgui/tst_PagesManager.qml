import QtQuick 2.12
import QtTest 1.12
import com.imtcore.imtqml 1.0
import imtcontrols 1.0
import imtgui 1.0
import imtdocgui 1.0
import imtauthgui 1.0

TestCase {
	id: testCase

	name: "PagesManager"
	when: windowShown

	Component {
		id: managerComp

		PagesManager {
			width: 400
			height: 400
		}
	}

	Component {
		id: modelComp

		TreeItemModel {
		}
	}

	Component {
		id: documentServiceComp

		QtObject {
			property bool isDirty: false

			function getOpenedDocumentIds(){
				return ["d1"]
			}

			function documentIsDirty(documentId){
				return isDirty
			}
		}
	}

	Component {
		id: popupContainerComp

		PopupContainer {
			property int count: 0

			function addMessage(type, message, autoClose, id, options){
				count++
			}
		}
	}

	function init(){
		failOnWarning(/Cannot assign/)
	}

	function pagesModel(ids){
		let model = createTemporaryObject(modelComp, testCase)
		for (let i = 0; i < ids.length; ++i){
			let index = model.insertNewItem()
			model.setData("id", ids[i], index)
			model.setData("name", ids[i], index)
			model.setData("source", "qrc:/qml/Dummy" + ids[i] + ".qml", index)
		}

		return model
	}

	// The lists of the previous organization would be read again with the session of the next one
	function test_thePagesOfThePreviousOrganizationGoAtOnce(){
		let manager = createTemporaryObject(managerComp, testCase.parent)
		manager.__rebuildPages(pagesModel(["A", "B"]))
		verify(!manager.__isTenantChanging)

		let previousTenantId = AuthorizationController.currentTenantId
		AuthorizationController.currentTenantId = "next-organization"
		let pagesLeft = manager.__pagesList.getItemsCount()
		let isTenantChanging = manager.__isTenantChanging
		AuthorizationController.currentTenantId = previousTenantId
		compare(pagesLeft, 0)
		verify(isTenantChanging)

		manager.__rebuildPages(pagesModel(["B"]))
		compare(manager.__pagesList.getItemsCount(), 1)
		verify(!manager.__isTenantChanging)
	}

	function test_lostChangesOfATakenPageAreTold_data(){
		return [
			{"tag": "unsaved changes", "isDirty": true, "isTaken": true, "told": 1},
			{"tag": "nothing unsaved", "isDirty": false, "isTaken": true, "told": 0},
			{"tag": "the page stays", "isDirty": true, "isTaken": false, "told": 0}
		]
	}

	function test_lostChangesOfATakenPageAreTold(data){
		let popupContainer = createTemporaryObject(popupContainerComp, testCase.parent)
		let previous = PopupManager.popupContainer
		PopupManager.registerPopupContainer(popupContainer)
		let documentService = createTemporaryObject(documentServiceComp, testCase, {"isDirty": data.isDirty})
		MainDocumentService.registerDocumentService("Texts", documentService)

		let manager = createTemporaryObject(managerComp, testCase.parent)
		manager.__watchUnsavedChanges()
		if (data.isTaken){
			MainDocumentService.unregisterDocumentService(documentService)
		}
		wait(400)
		compare(popupContainer.count, data.told)

		MainDocumentService.unregisterDocumentService(documentService)
		PopupManager.registerPopupContainer(previous)
	}

	// A page opened by a change of access is inserted at the place of the shown page: its delegate is shown
	// while its row is still empty and must not be loaded without a source
	function test_aPageInsertedAtTheShownPlaceIsNotLoadedWithoutASource(){
		let manager = createTemporaryObject(managerComp, testCase.parent)
		manager.__rebuildPages(pagesModel(["A", "B"]))
		manager.activePageIndex = 1

		verify(manager.__updatePages(pagesModel(["A", "New", "B"])))
		compare(manager.__pagesList.getItemsCount(), 3)
		compare(manager.__pagesList.getData("id", 1), "New")
		compare(manager.__pagesList.getData("source", 1), "qrc:/qml/DummyNew.qml")
	}
}
