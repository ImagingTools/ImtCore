import QtQuick 2.12

/*
	imtbase::CTreeItemModel for an application without the C++ of ImtCore.
	The rows are objects of keys and values, a value can be a nested TreeItemModel. The ListModel is what the views see
	of the rows: it does not follow them while the updates are disabled or the signals are blocked.
*/
ListModel {
	id: root

	dynamicRoles: true

	property string state: ""

	property var __rows: []
	property var __roles: []
	property var __queryParams: ({})
	property var __parentModel: null
	property bool __isArray: false
	property bool __isUpdateEnabled: true
	property bool __isBlocked: false
	property bool __isFilling: false
	property bool __isStale: false
	property bool __isShowing: false
	property int __transactionCount: 0
	property int __changeCount: 0

	signal modelChanged()
	signal needsReload()

	// A delegate writes a role of its row (model.name = "x")
	onDataChanged: function(topLeft){
		if (!root.__isShowing){
			root.__takeShownRow(topLeft.row)
		}
	}

	function beginChanges(){
		root.__transactionCount++

		return true
	}

	function endChanges(){
		root.__transactionCount--

		if (root.__changeCount > 0 && root.__transactionCount === 0){
			root.__onModelChanged()
			root.__changeCount = 0

			return true
		}

		return false
	}

	function setUpdateEnabled(updateEnabled){
		root.__isUpdateEnabled = updateEnabled
		root.__showStaleRows()
	}

	// QObject::blockSignals: returns the previous state
	function blockSignals(block){
		let wasBlocked = root.__isBlocked
		root.__isBlocked = block
		root.__showStaleRows()

		return wasBlocked
	}

	function refresh(){
		root.__showRows()
	}

	function getItemsCount(){
		return root.__rows.length
	}

	function insertNewItem(index){
		let row = index === undefined ? root.__rows.length : index
		if (row < 0 || row > root.__rows.length){
			return -1
		}

		root.__rows.splice(row, 0, {})

		if (root.__rows.length > 1){
			root.__isArray = true
		}

		if (root.__canShow()){
			insert(row, {})
		}

		if (root.__isUpdateEnabled){
			root.__onModelChanged()
		}

		return row
	}

	function insertNewItemWithParameters(index, parameters){
		if (index < 0 || index > root.__rows.length){
			return
		}

		let row = {}
		for (let key in parameters){
			row[key] = parameters[key]
			root.__adopt(row[key])
			root.__addRole(key)
		}

		root.__rows.splice(index, 0, row)

		if (root.__canShow()){
			insert(index, row)
		}

		root.__onModelChanged()
	}

	function removeItem(index){
		if (index < 0 || index > root.__rows.length - 1){
			return -1
		}

		root.__rows.splice(index, 1)

		if (root.__canShow()){
			remove(index, 1)
		}

		if (root.__rows.length === 0){
			root.__isArray = false
		}

		if (root.__isUpdateEnabled){
			root.__onModelChanged()
		}

		return index
	}

	function swapItems(index1, index2){
		let rowCount = root.__rows.length
		if (index1 < 0 || index1 >= rowCount || index2 < 0 || index2 >= rowCount){
			return false
		}

		if (index1 === index2){
			return true
		}

		let row = root.__rows[index1]
		root.__rows[index1] = root.__rows[index2]
		root.__rows[index2] = row

		if (root.__canShow()){
			let first = Math.min(index1, index2)
			let last = Math.max(index1, index2)
			move(first, last, 1)
			if (last - first > 1){
				move(last - 1, first, 1)
			}
		}

		return true
	}

	function clear(){
		root.__rows = []

		if (root.__canShow()){
			root.__showRows()
		}

		if (root.__isUpdateEnabled){
			root.__onModelChanged()
		}
	}

	function setData(key, value, index = 0){
		if (root.__isUpdateEnabled){
			root.beginChanges()
		}

		let retVal = root.__setValue(key, value, index)

		if (root.__isUpdateEnabled){
			root.endChanges()
		}

		return retVal
	}

	function removeData(key, index = 0){
		if (index < 0 || index > root.__rows.length - 1){
			return false
		}

		delete root.__rows[index][key]

		if (root.__roles.includes(key)){
			root.__showValue(index, key, undefined)
		}

		if (root.__isUpdateEnabled){
			root.__onModelChanged()
		}

		return true
	}

	function getData(key, index = 0){
		return root.containsKey(key, index) ? root.__rows[index][key] : undefined
	}

	function containsKey(key, index = 0){
		let row = root.__rows[index]

		return row !== undefined && Object.prototype.hasOwnProperty.call(row, key)
	}

	function isValidData(key, index = 0){
		return root.getData(key, index) !== undefined
	}

	function getKeys(index = 0){
		let row = root.__rows[index]

		return row === undefined ? [] : Object.keys(row)
	}

	function addTreeModel(key, index = 0){
		if (root.__isUpdateEnabled){
			root.beginChanges()
		}

		if (root.__rows.length === 0 && index === 0){
			root.insertNewItem()
		}

		let retVal = null
		if (index >= 0 && index < root.__rows.length){
			retVal = root.getTreeItemModel(key, index)
			if (retVal === null){
				retVal = root.__createModel(root)
				root.setData(key, retVal, index)
			}
			else{
				retVal.clear()
			}
		}

		if (root.__isUpdateEnabled){
			root.endChanges()
		}

		return retVal
	}

	function setExternTreeModel(key, externTreeModel, index = 0){
		if (root.__isUpdateEnabled){
			root.beginChanges()
		}

		if (root.__rows.length === 0 && index === 0){
			root.insertNewItem()
		}

		let retVal = index >= 0 && index < root.__rows.length
		if (retVal){
			root.__adopt(externTreeModel)
			root.setData(key, externTreeModel, index)
		}

		if (root.__isUpdateEnabled){
			root.endChanges()
		}

		return retVal
	}

	function getTreeItemModel(key, index = 0){
		let value = root.getData(key, index)

		return value instanceof TreeItemModel ? value : null
	}

	function isTreeModel(key, index = 0){
		return root.getTreeItemModel(key, index) !== null
	}

	function getParent(){
		return root.__parentModel
	}

	function getModelFromItem(index = 0){
		if (root.__rows.length <= index){
			return null
		}

		let retVal = root.__createModel(null)

		return retVal.copyItemDataFromModel(0, root, index) ? retVal : null
	}

	function copy(sourceModel){
		if (!sourceModel){
			return false
		}

		root.__rows = sourceModel.__rows.map(root.__copyRow)
		root.__roles = sourceModel.__roles.slice()
		root.__queryParams = Object.assign({}, sourceModel.__queryParams)
		root.__isArray = sourceModel.__isArray
		root.state = sourceModel.state

		if (root.__canShow()){
			root.__showRows()
		}

		root.__onModelChanged()

		return true
	}

	function copyMe(){
		let retVal = root.__createModel(null)

		return retVal.copy(root) ? retVal : null
	}

	function copyItemDataFromModel(index, externTreeModel, externIndex = 0){
		if (root.__isUpdateEnabled){
			root.beginChanges()
		}

		root.removeItem(index)
		root.insertNewItem(index)

		let retVal = true
		for (let key of externTreeModel.getKeys(externIndex)){
			let value = externTreeModel.getData(key, externIndex)
			if (value instanceof TreeItemModel){
				retVal = root.addTreeModel(key, index).copy(value)
			}
			else{
				retVal = root.setData(key, value, index)
			}

			if (!retVal){
				break
			}
		}

		if (root.__isUpdateEnabled){
			root.endChanges()
		}

		return retVal
	}

	function copyItemDataToModel(index, externTreeModel, externIndex = 0){
		let retVal = false
		for (let key of root.getKeys(index)){
			retVal = externTreeModel.setData(key, root.getData(key, index), externIndex)
			if (!retVal){
				break
			}
		}

		return retVal
	}

	function isEqualWithModel(externModel){
		if (!externModel || root.__rows.length !== externModel.__rows.length){
			return false
		}

		for (let i = 0; i < root.__rows.length; i++){
			let keys = externModel.getKeys(i)
			if (root.getKeys(i).length !== keys.length){
				return false
			}

			for (let key of keys){
				if (!root.containsKey(key, i) || !root.__isEqualValue(root.__rows[i][key], externModel.__rows[i][key])){
					return false
				}
			}
		}

		return true
	}

	function isArray(){
		return root.__isArray
	}

	function setIsArray(value){
		root.__isArray = value
	}

	function setQueryParam(key, value){
		root.__queryParams[key] = value
	}

	function getQueryParam(key){
		return root.__queryParams[key]
	}

	function takeQueryParam(key){
		let retVal = root.__queryParams[key]
		delete root.__queryParams[key]

		return retVal
	}

	function getQueryParams(){
		return root.__queryParams
	}

	function clearQueryParams(){
		root.__queryParams = {}
	}

	function createFromJson(json){
		if (root.__isUpdateEnabled){
			root.beginChanges()
		}

		root.clear()

		let retVal = false
		try {
			let document = JSON.parse(json)
			retVal = Array.isArray(document) ? root.__parseArray(document) : root.__parseObject(document, 0)
		}
		catch (error){
			console.error("Error during parsing JSON document:", error.message, "content:", json)
		}

		if (root.__isUpdateEnabled){
			root.endChanges()
		}

		return retVal
	}

	function toJson(){
		return JSON.stringify(root.__toValue())
	}

	function __onModelChanged(){
		if (root.__transactionCount > 0){
			root.__changeCount++

			return
		}

		if (root.__isUpdateEnabled && !root.__isBlocked){
			root.modelChanged()
		}

		if (root.__parentModel && root.__parentModel.__isUpdateEnabled){
			root.__parentModel.__onModelChanged()
		}
	}

	// False: the views do not learn of the change now
	function __canShow(){
		let retVal = root.__isUpdateEnabled && !root.__isBlocked && !root.__isFilling
		if (!retVal){
			root.__isStale = true
		}

		return retVal
	}

	function __showStaleRows(){
		if (root.__isStale && root.__canShow()){
			root.__showRows()
		}
	}

	function __showRows(){
		root.__isStale = false

		if (count > 0){
			remove(0, count)
		}

		if (root.__rows.length > 0){
			append(root.__rows)
		}
	}

	function __showValue(index, key, value){
		if (root.__canShow()){
			root.__isShowing = true
			setProperty(index, key, value)
			root.__isShowing = false
		}
	}

	function __takeShownRow(index){
		let shownRow = get(index)
		for (let key of root.__roles){
			let value = shownRow[key]
			if (value !== undefined && value !== root.__rows[index][key]){
				root.__rows[index][key] = value
				root.__onModelChanged()
			}
		}
	}

	function __addRole(key){
		if (!root.__roles.includes(key)){
			root.__roles.push(key)
		}
	}

	function __adopt(model){
		if (model instanceof TreeItemModel){
			model.__parentModel = root
		}
	}

	function __createModel(parentModel){
		let retVal = Qt.createComponent("TreeItemModel.qml").createObject(parentModel)
		retVal.__parentModel = parentModel

		return retVal
	}

	function __setValue(key, value, index){
		if (root.__rows.length === 0 && index === 0){
			root.insertNewItem()
		}

		if (index < 0 || index > root.__rows.length - 1){
			return false
		}

		root.__addRole(key)

		if (root.containsKey(key, index) && root.__rows[index][key] === value){
			return true
		}

		root.__rows[index][key] = value

		if (value instanceof TreeItemModel && value.__parentModel === null){
			value.__parentModel = root
		}

		root.__showValue(index, key, value)

		if (root.__isUpdateEnabled){
			root.__onModelChanged()
		}

		return true
	}

	function __copyRow(sourceRow){
		let row = {}
		for (let key in sourceRow){
			let value = sourceRow[key]
			if (value instanceof TreeItemModel){
				row[key] = root.__createModel(root)
				row[key].copy(value)
			}
			else{
				row[key] = value
			}
		}

		return row
	}

	// The nested models and the scalar values are compared
	function __isEqualValue(value, externValue){
		if (externValue instanceof TreeItemModel){
			return value instanceof TreeItemModel && externValue.isEqualWithModel(value)
		}

		return typeof externValue === "object" || value === externValue
	}

	// The views get the parsed rows at once
	function __parseArray(values){
		root.__isFilling = true

		let retVal = true
		for (let value of values){
			// An array in an array is not supported
			if (Array.isArray(value)){
				retVal = false
				break
			}

			let index = root.insertNewItem()
			if (value !== null && typeof value === "object"){
				retVal = root.__parseObject(value, index)
			}
			else{
				retVal = root.setData("", value, index)
			}

			if (!retVal){
				break
			}
		}

		root.__isFilling = false
		root.__showStaleRows()

		return retVal
	}

	function __parseObject(object, index){
		if (object === null || typeof object !== "object"){
			return false
		}

		let wasFilling = root.__isFilling
		root.__isFilling = true

		let retVal = true
		for (let key in object){
			let value = object[key]
			if (value === null || typeof value !== "object"){
				retVal = root.setData(key, value, index)
			}
			else{
				let treeItemModel = root.addTreeModel(key, index)
				if (Array.isArray(value)){
					treeItemModel.setIsArray(true)
					retVal = treeItemModel.__parseArray(value)
				}
				else if (Object.keys(value).length > 0){
					retVal = treeItemModel.__parseObject(value, 0)
				}
			}

			if (!retVal){
				break
			}
		}

		root.__isFilling = wasFilling
		root.__showStaleRows()

		return retVal
	}

	// An array when it is one or has several rows, else the object of the only row
	function __toValue(){
		if (root.__isArray || root.__rows.length > 1){
			return root.__rows.map(root.__rowToValue)
		}

		return root.__rows.length > 0 ? root.__rowToValue(root.__rows[0]) : {}
	}

	function __rowToValue(row){
		let keys = Object.keys(row)
		if (keys.length === 1 && keys[0] === ""){
			return root.__valueToValue(row[""])
		}

		let retVal = {}
		for (let key of keys){
			retVal[key] = root.__valueToValue(row[key])
		}

		return retVal
	}

	function __valueToValue(value){
		if (value instanceof TreeItemModel){
			return value.__toValue()
		}

		return value === undefined ? null : value
	}
}
