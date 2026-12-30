import QtQuick 2.12
import QtTest 1.12
import com.imtcore.imtqml 1.0

/*
	Runs with the C++ type (ImtCoreQmlTest) and with Qml/imtqml/TreeItemModel.qml in a browser runtime
	(Tools/JQML/v5/tests/unit/ImtQml.test.js): both have to behave alike.
*/
TestCase {
	id: testCase

	name: "TreeItemModel"

	property int changes: 0
	property int childChanges: 0

	TreeItemModel {
		id: treeModel

		onModelChanged: {
			testCase.changes++
		}
	}

	TreeItemModel {
		id: otherModel
	}

	ListView {
		id: listView

		width: 100
		height: 1000

		delegate: Item {
			width: 100
			height: 10

			property var name: model.name
		}
	}

	function init(){
		listView.model = null
		treeModel.setUpdateEnabled(true)
		treeModel.clear()
		treeModel.setIsArray(false)
		otherModel.clear()
		otherModel.setIsArray(false)
		testCase.changes = 0
	}

	function shownNames(){
		listView.forceLayout()

		let retVal = []
		for (let i = 0; i < listView.count; i++){
			retVal.push(listView.itemAtIndex(i).name)
		}

		return retVal.join()
	}

	function test_setDataMakesTheFirstRow(){
		verify(treeModel.setData("id", "a"))

		compare(treeModel.getItemsCount(), 1)
		compare(treeModel.getData("id"), "a")
		compare(treeModel.getData("id", 0), "a")
		compare(testCase.changes, 1)
		verify(!treeModel.setData("id", "b", 1))
		verify(!treeModel.setData("id", "b", -1))
	}

	function test_sameValueIsNoChange(){
		treeModel.setData("id", "a")
		testCase.changes = 0

		verify(treeModel.setData("id", "a"))

		compare(testCase.changes, 0)
	}

	function test_insertAndRemove(){
		compare(treeModel.insertNewItem(), 0)
		compare(treeModel.insertNewItem(), 1)
		compare(treeModel.insertNewItem(0), 0)
		compare(treeModel.insertNewItem(9), -1)
		treeModel.setData("id", "first", 0)
		treeModel.setData("id", "last", 2)

		compare(treeModel.removeItem(1), 1)
		compare(treeModel.removeItem(5), -1)

		compare(treeModel.getItemsCount(), 2)
		compare(treeModel.getData("id", 0), "first")
		compare(treeModel.getData("id", 1), "last")
	}

	function test_keysOfARow(){
		treeModel.setData("b", 1)
		treeModel.setData("a", 2)
		treeModel.insertNewItem()

		compare(treeModel.getKeys().join(), "b,a")
		compare(treeModel.getKeys(1).length, 0)
		compare(treeModel.getKeys(7).length, 0)
		verify(treeModel.containsKey("a"))
		verify(!treeModel.containsKey("a", 1))
		verify(!treeModel.containsKey("c"))
		verify(!treeModel.isValidData("a", 1))

		verify(treeModel.removeData("b"))
		compare(treeModel.getKeys().join(), "a")
		compare(treeModel.getData("b"), undefined)
		verify(!treeModel.removeData("a", 5))
	}

	function test_transactionReportsOnce(){
		treeModel.beginChanges()
		treeModel.setData("a", 1)
		treeModel.setData("b", 2)
		treeModel.insertNewItem()
		compare(testCase.changes, 0)

		verify(treeModel.endChanges())

		compare(testCase.changes, 1)
		treeModel.beginChanges()
		verify(!treeModel.endChanges())
		compare(testCase.changes, 1)
	}

	function test_disabledUpdatesReportNothing(){
		treeModel.setUpdateEnabled(false)
		treeModel.setData("a", 1)
		treeModel.insertNewItem()
		treeModel.setUpdateEnabled(true)

		compare(testCase.changes, 0)
		compare(treeModel.getItemsCount(), 2)
	}

	function test_nestedModelReportsToItsParent(){
		let child = treeModel.addTreeModel("items")
		verify(treeModel.isTreeModel("items"))
		compare(child.getParent(), treeModel)
		testCase.changes = 0

		child.setData("id", "x")

		compare(testCase.changes, 1)
		compare(treeModel.getTreeItemModel("items").getData("id"), "x")
		compare(treeModel.getTreeItemModel("nothing"), null)
		compare(treeModel.addTreeModel("items").getItemsCount(), 0)
		compare(treeModel.addTreeModel("items", 4), null)
	}

	function test_externModel(){
		otherModel.setData("id", "x")
		verify(treeModel.setExternTreeModel("extern", otherModel))

		compare(treeModel.getTreeItemModel("extern").getData("id"), "x")
		verify(!treeModel.setExternTreeModel("extern", otherModel, 3))
	}

	function test_jsonRoundTrip(){
		let source = '{"data":{"id":"a","count":2,"real":1.5,"flag":true,"none":null,"list":[{"id":1},{"id":2}],"one":[{"id":3}],"values":["x","y"],"empty":[]}}'
		verify(treeModel.createFromJson(source))

		compare(testCase.changes, 1)
		let data = treeModel.getTreeItemModel("data")
		compare(data.getData("id"), "a")
		compare(data.getData("count"), 2)
		compare(data.getData("real"), 1.5)
		compare(data.getData("flag"), true)
		compare(data.getTreeItemModel("list").getItemsCount(), 2)
		compare(data.getTreeItemModel("list").getData("id", 1), 2)
		verify(data.getTreeItemModel("one").isArray())
		compare(data.getTreeItemModel("values").getData("", 1), "y")
		compare(data.getTreeItemModel("empty").getItemsCount(), 0)

		let result = JSON.parse(treeModel.toJson())
		compare(result.data.list.length, 2)
		compare(result.data.one.length, 1)
		compare(result.data.one[0].id, 3)
		compare(result.data.values.join(), "x,y")
		compare(result.data.empty.length, 0)
		compare(result.data.count, 2)
	}

	function test_jsonArray(){
		verify(treeModel.createFromJson('[{"id":"a"},{"id":"b"}]'))

		compare(treeModel.getItemsCount(), 2)
		verify(treeModel.isArray())
		compare(JSON.parse(treeModel.toJson())[1].id, "b")
	}

	function test_brokenJson(){
		treeModel.setData("a", 1)

		verify(!treeModel.createFromJson('{"a":'))
		compare(treeModel.getItemsCount(), 0)
		verify(!treeModel.createFromJson('[[1]]'))
	}

	function test_copyIsIndependent(){
		treeModel.createFromJson('{"id":"a","items":[{"id":1},{"id":2}]}')
		treeModel.state = "Ready"

		verify(otherModel.copy(treeModel))
		verify(otherModel.isEqualWithModel(treeModel))
		compare(otherModel.state, "Ready")

		otherModel.getTreeItemModel("items").setData("id", 5, 0)

		compare(treeModel.getTreeItemModel("items").getData("id", 0), 1)
		verify(!otherModel.isEqualWithModel(treeModel))
		verify(!otherModel.copy(null))

		let copy = treeModel.copyMe()
		verify(copy.isEqualWithModel(treeModel))
		verify(!treeModel.isEqualWithModel(null))
	}

	function test_copyOfItems(){
		treeModel.createFromJson('[{"id":"a","items":[{"id":1}]},{"id":"b"}]')

		otherModel.insertNewItem()
		verify(otherModel.copyItemDataFromModel(0, treeModel, 0))
		compare(otherModel.getItemsCount(), 1)
		compare(otherModel.getData("id"), "a")
		compare(otherModel.getTreeItemModel("items").getData("id"), 1)

		verify(treeModel.copyItemDataToModel(1, otherModel, 0))
		compare(otherModel.getData("id"), "b")

		let item = treeModel.getModelFromItem(1)
		compare(item.getItemsCount(), 1)
		compare(item.getData("id"), "b")
		compare(treeModel.getModelFromItem(2), null)
	}

	function test_insertWithParameters(){
		treeModel.insertNewItemWithParameters(0, {"id": "a", "name": "A"})
		treeModel.insertNewItemWithParameters(5, {"id": "b"})

		compare(treeModel.getItemsCount(), 1)
		compare(treeModel.getData("name"), "A")
	}

	function test_swap(){
		treeModel.createFromJson('[{"id":"a"},{"id":"b"},{"id":"c"},{"id":"d"}]')

		verify(treeModel.swapItems(3, 1))
		verify(!treeModel.swapItems(0, 4))
		verify(treeModel.swapItems(2, 2))

		let ids = [0, 1, 2, 3].map(function(i){ return treeModel.getData("id", i) })
		compare(ids.join(), "a,d,c,b")
	}

	function test_queryParams(){
		treeModel.setQueryParam("a", "1")

		compare(String(treeModel.getQueryParam("a")), "1")
		compare(String(treeModel.takeQueryParam("a")), "1")
		verify(!treeModel.getQueryParam("a") || String(treeModel.getQueryParam("a")) === "")
	}

	function test_viewShowsTheRows(){
		treeModel.createFromJson('[{"name":"a"},{"name":"b"},{"name":"c"}]')
		listView.model = treeModel
		compare(shownNames(), "a,b,c")

		treeModel.setData("name", "B", 1)
		compare(shownNames(), "a,B,c")

		treeModel.insertNewItem(0)
		treeModel.setData("name", "new", 0)
		compare(shownNames(), "new,a,B,c")

		treeModel.removeItem(1)
		compare(shownNames(), "new,B,c")

		treeModel.swapItems(0, 2)
		compare(shownNames(), "c,B,new")

		treeModel.createFromJson('[{"name":"x"},{"name":"y"}]')
		compare(shownNames(), "x,y")
	}

	function test_viewShowsRowsOfDisabledUpdatesOnceTheyAreThere(){
		treeModel.createFromJson('[{"name":"a"}]')
		treeModel.setUpdateEnabled(false)
		treeModel.insertNewItem()
		treeModel.setData("name", "b", 1)
		treeModel.setUpdateEnabled(true)
		listView.model = treeModel

		compare(shownNames(), "a,b")
	}

	// TreeViewGql.insertTree of imtcontrols
	function test_blockedSignals(){
		treeModel.createFromJson('[{"name":"a"}]')
		listView.model = treeModel
		testCase.changes = 0

		compare(treeModel.blockSignals(true), false)
		compare(treeModel.blockSignals(true), true)
		treeModel.insertNewItem()
		treeModel.setData("name", "b", 1)
		compare(testCase.changes, 0)
		compare(treeModel.blockSignals(false), true)

		listView.model = null
		listView.model = treeModel
		compare(shownNames(), "a,b")
	}

	function test_delegateWritesItsRow(){
		treeModel.createFromJson('[{"name":"a"},{"name":"b"}]')
		listView.model = treeModel
		listView.delegate = writingDelegateComp
		listView.forceLayout()
		listView.itemAtIndex(1).write("written")

		compare(treeModel.getData("name", 1), "written")
		compare(treeModel.getData("name", 0), "a")
	}

	Component {
		id: writingDelegateComp

		Item {
			width: 100
			height: 10

			property var name: model.name

			function write(value){
				model.name = value
			}
		}
	}
}
