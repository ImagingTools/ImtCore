import QtQuick 2.12
import QtTest 1.12
import imtcolgui 1.0

TestCase {
	id: testCase

	name: "CollectionCommandsViewOnly"
	when: windowShown

	// A collection view with the parts the delegate reads; "accessLevels" holds the access level of each row, all rows are selected
	Component {
		id: collectionViewComp

		Item {
			id: collectionViewItem

			property string collectionId: "Documents"
			property var accessLevels: []
			property var commandsController: QtObject {
				property bool editIsEnabled: true

				function setCommandIsEnabled(commandId, isEnabled){}

				function commandIsEnabled(commandId){
					return commandId === "Edit" && editIsEnabled
				}

				function commandExists(commandId){
					return commandId === "Edit"
				}

				signal commandsChanged()
			}
			property var dataController: QtObject {
				signal elementsReceived(var elements)
			}
			property var documentCollectionFilter: null
			property Item table: Item {
				property var elements: QtObject {
					function getData(key, index){
						return collectionViewItem.accessLevels[index]
					}

					function containsKey(key, index){
						return key === "sharingAccess" && collectionViewItem.accessLevels[index] !== ""
					}
				}

				function getSelectedIndexes(){
					return Object.keys(collectionViewItem.accessLevels)
				}
			}

			signal selectionChanged(var selectedIds, var selectedIndexes)
		}
	}

	Component {
		id: delegateComp

		CollectionViewCommandsDelegateBase {
			property var openedDialogs: []
			property int editCount: 0

			canRename: true
			canSetDescription: true

			function onEdit(){
				editCount++
			}

			function onRename(){
				openedDialogs.push("Rename")
			}

			function onSetDescription(){
				openedDialogs.push("SetDescription")
			}
		}
	}

	function createDelegate(accessLevels){
		let view = createTemporaryObject(collectionViewComp, testCase, {"accessLevels": accessLevels})

		return createTemporaryObject(delegateComp, testCase, {"collectionView": view})
	}

	function test_renameAndDescription_data(){
		return [
			{tag: "collection without sharing", accessLevels: [""], isAllowed: true},
			{tag: "own document", accessLevels: ["Owner"], isAllowed: true},
			{tag: "shared for editing", accessLevels: ["Edit"], isAllowed: true},
			{tag: "view only", accessLevels: ["View"], isAllowed: false},
			{tag: "view only among others", accessLevels: ["Owner", "View"], isAllowed: false}
		]
	}

	// F2 calls commandHandle("Rename") directly, past the context menu
	function test_renameAndDescription(data){
		let delegate = createDelegate(data.accessLevels)

		delegate.commandHandle("Rename")
		delegate.commandHandle("SetDescription")

		compare(delegate.openedDialogs.length, data.isAllowed ? 2 : 0)
	}

	function test_contextMenu_data(){
		return test_renameAndDescription_data()
	}

	function test_contextMenu(data){
		let delegate = createDelegate(data.accessLevels)
		delegate.setupContextMenu()

		let checkedCount = 0
		let menuModel = delegate.getContextMenuModel()
		for (let i = 0; i < menuModel.getItemsCount(); i++){
			let commandId = menuModel.getData("id", i)
			if (commandId === "Rename" || commandId === "SetDescription"){
				compare(menuModel.getData("isEnabled", i), data.isAllowed)
				checkedCount++
			}
		}

		compare(checkedCount, 2)
	}

	function test_viewOnlyDocumentIsOpened(){
		let delegate = createDelegate(["View"])

		delegate.commandHandle("Edit")

		compare(delegate.editCount, 1)
	}

	function test_disabledEditForbidsRename(){
		let delegate = createDelegate(["Owner"])
		delegate.collectionView.commandsController.editIsEnabled = false

		delegate.commandHandle("Rename")

		compare(delegate.openedDialogs.length, 0)
	}
}
