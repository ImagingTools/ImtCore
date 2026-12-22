import QtQuick 2.12
import QtTest 1.12
import imtguigql 1.0

TestCase {
	id: testCase
	name: "SelectableCollectionEditor"
	when: windowShown

	Component {
		id: viewComp

		RemoteCollectionView {
			id: view
			visible: false
			tableViewParamsStoredServer: false
			loadingDataAfterHeadersReceived: false
			property int refreshCount: 0

			function doUpdateGui(){
				view.refreshCount++
			}
		}
	}

	Component {
		id: editorComp

		SelectableCollectionEditor {
			visible: false
		}
	}

	function sentFilter(view){
		verify(view.filterMenu.enabledFilters["ObjectIdFilter"])
		return JSON.parse(view.filterMenu.registeredFilters["ObjectIdFilter"].toJson())
	}

	function createEditor(selectedIds){
		let editor = createTemporaryObject(editorComp, testCase)
		verify(editor)
		editor.targetCollectionView = createTemporaryObject(viewComp, testCase)
		editor.sourceCollectionView = createTemporaryObject(viewComp, testCase)
		editor.targetCollectionView.refreshCount = 0
		editor.sourceCollectionView.refreshCount = 0
		editor.selectedIds = selectedIds
		return editor
	}

	function test_selectedElementsAreListedAndExcluded(){
		let editor = createEditor(["a", "b"])

		let targetFilter = sentFilter(editor.targetCollectionView)
		compare(targetFilter.objectIds, ["a", "b"])
		compare(targetFilter.conditionType, "In")
		compare(editor.targetCollectionView.refreshCount, 1)

		let sourceFilter = sentFilter(editor.sourceCollectionView)
		compare(sourceFilter.objectIds, ["a", "b"])
		compare(sourceFilter.conditionType, "NotIn")
		compare(editor.sourceCollectionView.refreshCount, 1)
	}

	// The remove button takes the IDs out of the same list and emits the signal
	function test_removalInPlaceChangesBothFilters(){
		let editor = createEditor(["a", "b"])
		editor.selectedIds.splice(0, 1)
		editor.selectionChanged()

		compare(sentFilter(editor.targetCollectionView).objectIds, ["b"])
		compare(sentFilter(editor.sourceCollectionView).objectIds, ["b"])
	}

	// The server refuses an empty list of IDs, so nothing is requested and the rows are cleared
	function test_emptySelectionClearsTheList(){
		let editor = createEditor(["a"])
		let target = editor.targetCollectionView
		verify(target.dataController)
		target.dataController.elementsModel.insertNewItem()
		target.dataController.elementsReceived(target.dataController.elementsModel)
		compare(target.table.elementsCount, 1)

		target.refreshCount = 0
		editor.sourceCollectionView.refreshCount = 0
		editor.selectedIds.splice(0, 1)
		editor.selectionChanged()

		compare(target.refreshCount, 0)
		compare(target.table.elementsCount, 0)
		compare(editor.sourceCollectionView.refreshCount, 1)
	}
}
