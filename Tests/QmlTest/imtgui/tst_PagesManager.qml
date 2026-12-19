import QtQuick 2.12
import QtTest 1.12
import com.imtcore.imtqml 1.0
import imtgui 1.0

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
