// SPDX-License-Identifier: LGPL-2.1-or-later OR GPL-2.0-or-later OR GPL-3.0-or-later OR LicenseRef-ImtCore-Commercial
import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0
import imtcolgui 1.0

/*!
	\qmltype CollectionComboBox
	\inqmlmodule imtcolgui
	\brief Combo box choosing one row of a small collection, read whole with the collection list request.

	Unlike \c CollectionSelectElementView the host keeps only the id: the title is taken from the loaded list.
	The first entry chooses none. A chosen row the list does not hold any more is kept and shown by its id.

	\qml
	CollectionComboBox {
		commandId: SupportProjectsSdlCommandIds.s_projectsList
		titleField: "name"
		selectedId: ticketData.m_projectId
		onEdited: ticketData.m_projectId = id
	}
	\endqml
*/
ComboBox {
	id: root

	//! GQL command-ID of the collection list request; empty leaves only the empty choice.
	property string commandId: ""
	property string idField: "id"
	property string titleField: "name"
	property string sortByField: root.titleField
	property string noneText: qsTr("None")
	//! Further fields of the rows to load, read with getFieldValue()
	property var extraFields: []

	//! Id of the chosen row, empty for none.
	property string selectedId: ""

	//! The user chose another row.
	signal edited(string id)
	//! The rows of the collection were (re)loaded.
	signal loaded()

	nameId: "name"
	model: itemsModel

	//! Override to add request headers.
	function getHeaders(){
		return {}
	}

	function reload(){
		if (root.commandId !== ""){
			provider.updateModel()
		}
		else{
			root.__rebuild()
		}
	}

	//! Title of a row by its id; the id itself if the list does not hold it.
	function getTitle(id){
		var index = root.__findIndex(id)

		return index > 0 ? String(itemsModel.getData("name", index)) : String(id)
	}

	//! A field of a loaded row (see extraFields); undefined while the row is not loaded.
	function getFieldValue(id, fieldId){
		var rows = provider.collectionModel
		var count = rows ? rows.getItemsCount() : 0
		for (var i = 0; i < count; i++){
			if (rows.containsKey(root.idField, i) && String(rows.getData(root.idField, i)) === String(id)){
				return rows.containsKey(fieldId, i) ? String(rows.getData(fieldId, i) || "") : ""
			}
		}

		return undefined
	}

	property bool __isUpdating: false

	function __findIndex(id){
		for (var i = 0; i < itemsModel.getItemsCount(); i++){
			if (String(itemsModel.getData("id", i)) === String(id)){
				return i
			}
		}

		return -1
	}

	function __addItem(id, title){
		var index = itemsModel.insertNewItem()
		itemsModel.setData("id", id, index)
		itemsModel.setData("name", title, index)
	}

	function __selectCurrent(){
		if (root.selectedId !== "" && root.__findIndex(root.selectedId) < 0){
			root.__addItem(root.selectedId, root.selectedId)
		}

		root.currentIndex = root.__findIndex(root.selectedId)
	}

	function __rebuild(){
		root.__isUpdating = true

		itemsModel.clear()
		root.__addItem("", root.noneText)

		var rows = provider.collectionModel
		var count = rows ? rows.getItemsCount() : 0
		for (var i = 0; i < count; i++){
			var id = rows.containsKey(root.idField, i) ? String(rows.getData(root.idField, i)) : ""
			if (id === ""){
				continue
			}

			var title = rows.containsKey(root.titleField, i) ? String(rows.getData(root.titleField, i)) : ""
			root.__addItem(id, title !== "" ? title : id)
		}

		root.__selectCurrent()

		root.__isUpdating = false
	}

	onSelectedIdChanged: {
		if (root.__isUpdating){
			return
		}

		root.__isUpdating = true
		root.__selectCurrent()
		root.__isUpdating = false
	}

	onCurrentIndexChanged: {
		if (root.__isUpdating || root.currentIndex < 0){
			return
		}

		var id = String(itemsModel.getData("id", root.currentIndex))
		if (id !== root.selectedId){
			root.__isUpdating = true
			root.selectedId = id
			root.__isUpdating = false

			root.edited(id)
		}
	}

	onCommandIdChanged: {
		root.reload()
	}

	Component.onCompleted: {
		root.reload()
	}

	TreeItemModel {
		id: itemsModel
	}

	CollectionDataProvider {
		id: provider
		commandId: root.commandId
		fields: [root.idField, root.titleField].concat(root.extraFields)
		sortByField: root.sortByField

		function getHeaders(){
			return root.getHeaders()
		}

		onModelUpdated: {
			root.__rebuild()
			root.loaded()
		}
	}
}