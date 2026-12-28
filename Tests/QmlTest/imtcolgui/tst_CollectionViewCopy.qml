// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import QtTest 1.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0
import imtcolgui 1.0

/**
	Copying from a collection: the menus of the rows and of the headers, apart from the commands on the rows.
*/
TestCase {
	id: testCase

	name: "CollectionViewCopy"
	when: windowShown

	Component {
		id: viewComp

		CollectionView {
			width: 900
			height: 500
			loadingDataAfterHeadersReceived: false
			cellSelectionEnabled: true
		}
	}

	Component {
		id: modelComp

		TreeItemModel {
		}
	}

	Component {
		id: pasteComp

		TextEdit {
			textFormat: TextEdit.PlainText
		}
	}

	function cleanup(){
		closeMenus()
	}

	function closeMenus(){
		while (ModalDialogManager.count > 0){
			ModalDialogManager.closeDialog()
		}
	}

	function createView(){
		let view = createTemporaryObject(viewComp, testCase.parent)
		let headers = createTemporaryObject(modelComp, testCase)
		let ids = [["name", "Name"], ["state", "State"]]
		for (let i = 0; i < ids.length; i++){
			let index = headers.insertNewItem()
			headers.setData("id", ids[i][0], index)
			headers.setData("name", ids[i][1], index)
		}

		let elements = createTemporaryObject(modelComp, testCase)
		for (let i = 0; i < 4; i++){
			let index = elements.insertNewItem()
			elements.setData("id", "id" + i, index)
			elements.setData("name", "Name " + i, index)
			elements.setData("state", "S" + i, index)
		}
		view.table.headers = headers
		view.table.elements = elements
		tryVerify(function(){ return view.table.elementsList.itemAtIndex(3) !== null }, 3000, "rows created")
		wait(50)

		return view
	}

	// The ids of the menu opened last
	function menuIds(){
		compare(ModalDialogManager.count, 1, "a menu is open")
		let model = ModalDialogManager.modalDialogModels.get(0).Parameters["model"]
		let ids = []
		for (let i = 0; i < model.getItemsCount(); i++){
			ids.push(model.getData("id", i))
		}

		return ids
	}

	function chooseInMenu(commandId){
		let dialog = ModalDialogManager.modalDialogModels.get(0)
		let menu = createTemporaryObject(dialog.Component, testCase.parent, dialog.Parameters)
		verify(menu)
		menu.finished(commandId, 0)
		closeMenus()
	}

	function clipboardText(){
		let field = createTemporaryObject(pasteComp, testCase)
		field.paste()

		return field.text
	}

	function clickRow(view, row, button){
		mouseClick(view.table.elementsList, 40, row * view.table.itemHeight + view.table.itemHeight / 2, button)
	}

	function clickHeader(view, headerId, button, modifiers){
		let header = findChild(view.table, headerId)
		verify(header)
		mouseClick(header, header.width / 2, header.height / 2, button, modifiers)
	}

	function test_rowMenuCopiesTheCell(){
		let view = createView()
		clickRow(view, 2, Qt.RightButton)
		let ids = menuIds()
		compare(ids.slice(ids.length - 2), ["CopyCells", "CopyCellsWithHeaders"])
		compare(view.getSelectedIds(), ["id2"], "the commands work on the row")

		chooseInMenu("CopyCells")
		compare(clipboardText(), "Name 2")
	}

	function test_rowMenuKeepsTheCommandsOfTheProduct(){
		let view = createView()
		let menuModel = view.commandsDelegate.getContextMenuModel()
		let index = menuModel.insertNewItem()
		menuModel.setData("id", "Edit", index)
		menuModel.setData("name", "Edit", index)

		clickRow(view, 0, Qt.RightButton)
		compare(menuIds(), ["Edit", "CopyCells", "CopyCellsWithHeaders"])
		compare(menuModel.getItemsCount(), 1, "the model of the product stays as it was")
	}

	function test_headerMenuCopiesTheColumn(){
		let view = createView()
		clickHeader(view, "state", Qt.RightButton, Qt.NoModifier)
		compare(menuIds(), ["SelectColumn", "CopyCells", "CopyCellsWithHeaders", "ColumnSettings"])
		chooseInMenu("CopyCellsWithHeaders")
		compare(clipboardText(), "State\nS0\nS1\nS2\nS3")
		verify(view.table.cellSelectionManager.isColumnSelected("state"))
	}

	function test_headerMenuCopiesAllPickedColumns(){
		let view = createView()
		clickHeader(view, "name", Qt.LeftButton, Qt.ControlModifier)
		clickHeader(view, "state", Qt.LeftButton, Qt.ControlModifier)
		clickHeader(view, "state", Qt.RightButton, Qt.NoModifier)
		chooseInMenu("CopyCells")
		compare(clipboardText().split("\n")[0], "Name 0\tS0")
	}

	function test_headerMenuWithoutColumnSettings(){
		let view = createView()
		view.headerRightClickEnabled = false
		clickHeader(view, "state", Qt.RightButton, Qt.NoModifier)
		compare(menuIds(), ["SelectColumn", "CopyCells", "CopyCellsWithHeaders"])
	}

	// Off, as by default, the view works as before: no copying in the menus, the header opens the column settings
	function test_offByDefault(){
		let view = createView()
		view.cellSelectionEnabled = false
		clickHeader(view, "name", Qt.LeftButton, Qt.ControlModifier)
		verify(!view.table.cellSelectionManager.active)

		clickRow(view, 1, Qt.RightButton)
		compare(ModalDialogManager.count, 0, "no command, no menu")

		clickHeader(view, "name", Qt.RightButton, Qt.NoModifier)
		compare(ModalDialogManager.count, 1)
		compare(ModalDialogManager.modalDialogModels.get(0).Parameters["model"], undefined, "the column settings, not a menu")
	}

	function test_menuByTheKeyboard(){
		let view = createView()
		clickRow(view, 1, Qt.LeftButton)
		keyClick(Qt.Key_Down)
		keyClick(Qt.Key_Menu)
		let ids = menuIds()
		compare(ids.slice(ids.length - 2), ["CopyCells", "CopyCellsWithHeaders"])
		compare(view.getSelectedIds(), ["id2"], "the commands work on the row of the cell")

		chooseInMenu("CopyCellsWithHeaders")
		compare(clipboardText(), "Name\nName 2")
	}

	function test_pickedCellsDoNotChangeTheSelectedRows(){
		let view = createView()
		clickRow(view, 1, Qt.LeftButton)
		compare(view.getSelectedIds(), ["id1"])
		clickHeader(view, "name", Qt.LeftButton, Qt.ControlModifier)
		compare(view.getSelectedIds(), ["id1"], "Remove and Edit still work on the selected row")
	}
}
