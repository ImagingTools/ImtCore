import QtQuick 2.0

QtObject {
	id: root;

	signal modelChanged(var changeSet)
	signal finished
	property bool enableNotifications: true
	property var owner

	property QtObject _internal: QtObject{
		property bool isTransaction: false // if true - transaction started else stopped
		property int countChanges: 0 // the number of changes during the transaction
		property var changeList: []
		property var removed: [] // removed keys of the root
		property bool isCreatedByOwner: false // made by fromObject() of its owner, which has to destroy it
		signal internalModelChanged(string name, var sender); // internal modelChanged

		onInternalModelChanged: {
			if (isTransaction){
				let changeObj = {};
				changeObj["name"] = name;
				changeObj["sender"] = sender;

				changeList.push(changeObj)

				countChanges++;

				return;
			}

			root.modelChanged([{"name":name,"sender":sender}]);
		}

		function startTransaction(){
			if (isTransaction){
				console.error("Unable to start transaction. Error: transaction already started.");

				return;
			}

			changeList = []
			isTransaction = true;
		}

		function stopTransaction(){
			if (!isTransaction){
				console.error("Unable to stop transaction. Error: there is no active transaction.");

				return;
			}

			if (countChanges > 0){
				root.modelChanged(changeList);

				countChanges = 0;
			}

			isTransaction = false;
		}

		function removeAt(key){
		// get index if value found otherwise -1
			let index = this.removed.indexOf(key)
			if (index > -1) { //if found
				this.removed.splice(index, 1)
			}
		}

		function containsInRemoved(key){
			let index = this.removed.indexOf(key)
			if (index > -1) {
				return true
			}

			return false
		}
	}

	Component.onCompleted: {
		connectProperties();
	}

	onModelChanged: {
		if(owner && owner.enableNotifications && owner.modelChanged){
			if (owner._internal.isTransaction){
				// concat() returns a new array rather than growing this one, so
				// the batched changes were counted but never actually kept.
				owner._internal.changeList = owner._internal.changeList.concat(changeSet)
				owner._internal.countChanges++
			}
			else{
				owner.modelChanged(changeSet)
			}
		}
	}

	function beginChanges(){
		this._internal.startTransaction();
	}

	function endChanges(){
		this._internal.stopTransaction();
	}

	function removeKey(key){
		let selfKeys = this.getProperties()
	
		if (selfKeys.includes(key)) {
			let currentVal = this[key]
			if (currentVal !== null && typeof currentVal === "object") {
				let rows = getRows(currentVal)
				if (currentVal.destroy){
					currentVal.destroy()
				}
				this[key] = null
				destroyCreatedObjects(rows)
			}
		}
	
		this._internal.removed.push(key)
	}

	property bool propertiesIsConnected: false

	function connectProperties(){
		if (propertiesIsConnected){
			return;
		}

		let self = this
		let list = getProperties()

		for(let name of list){
			this[name+'Changed'].connect(function(){
				if(self.enableNotifications)
					self._internal.internalModelChanged(name, self)
			}
			)
		}

		propertiesIsConnected = true;
	}

	function createMe(){
		return Qt.createComponent('BaseClass.qml').createObject()
	}

	function isEqualWithModel(model){
		if (!model || typeof this != typeof model){
			return false;
		}

		let selfKeys = this.getProperties()
		let sourceKeys = model.getProperties()

		if (selfKeys.length !== sourceKeys.length){
			return false;
		}

		for(let i = 0; i < selfKeys.length; i++){
			let key = selfKeys[i];

			if (sourceKeys[i] !== key && !sourceKeys.includes(key)){
				return false;
			}

			let value = this[key]
			let sourceValue = model[key]

			if (value === sourceValue){
				continue
			}

			if (!value || !sourceValue || typeof value !== 'object' || typeof sourceValue !== 'object'){
				return false;
			}

			if (value.isEqualWithModel){
				if (!value.isEqualWithModel(sourceValue)){
					return false;
				}
			}
			else if (Array.isArray(value) && Array.isArray(sourceValue)){
				// The arrays hold scalars, each object has its own array
				if (JSON.stringify(value) !== JSON.stringify(sourceValue)){
					return false;
				}
			}
			else{
				return false;
			}
		}

		return true;
	}

	function refresh(){
	}

	function copy(item){
		return copyFrom(item)
	}

	function copyMe(){
		let obj = createMe()
		obj.fromJSON(toJson())
		obj.connectProperties();

		return obj
	}

	function copyFrom(item){
		fromJSON(item.toJson())
		return true
	}

	function copyTo(item){
		item.fromJSON(toJson())
		return true
	}

	function createComponent(propertyId, typename){
	}


	function createElement(propertyId, typename){
	}

	function isArrayRequired(propertyId){
		return false
	}

	function areArrayElementsRequired(propertyId){
		return false
	}

	function isArrayValueValid(propertyId, value){
		if (value === null || value === undefined){
			return !isArrayRequired(propertyId)
		}
		if (!areArrayElementsRequired(propertyId)){
			return true
		}
		if (Array.isArray(value)){
			for (let element of value){
				if (element === null || element === undefined){
					return false
				}
			}
		}
		else if (value.hasNullElements && value.hasNullElements()){
			return false
		}

		return true
	}

	function getJSONKeyForProperty(propertyId){
		return propertyId
	}

	// for..in also gives the signals and the methods of the object: only a property has a change signal
	function getProperties(){
		let list = []
		for (let key in this){
			if (key === '__typename' || key.indexOf('m_') >= 0 && (key + 'Changed') in this){
				list.push(key)
			}
		}

		return list
	}

	function createFromJson(json){
		return fromJSON(json);
	}

	function toJson(){
		let list = getProperties()

		let json = '{'
		let isFirst = true
		for(let i = 0; i < list.length; i++){
			let key = list[i]
			if (!isArrayValueValid(key, this[key])){
				return ''
			}
			if (this[key] == null && this._internal.containsInRemoved(key)){
				continue
			}
			if (!isFirst) json += ','
			isFirst = false
			if(typeof this[key] === 'object'){
				if (Array.isArray(this[key])){
					json += '"' + this.getJSONKeyForProperty(key) + '":'

					json += "["

					for (let j = 0; j < this[key].length; j++){
						let value = this[key][j]
						if (j != 0){
							json += ", "
						}

						if (typeof value === "string"){
							value = JSON.stringify(value)
							json += value
						}
						else{
							json += value
						}
					}

					json += "]"
				}
				else if (this[key] !== null){
					let serializedValue = this[key].toJson()
					if (serializedValue === ''){
						return ''
					}
					json += '"' + this.getJSONKeyForProperty(key) + '":' + serializedValue
				}
				else{
					json += '"' + this.getJSONKeyForProperty(key) + '": null'
				}
			} else {
				let value = this[key]
				if (value === undefined){
					value = null
				}

				json += '"' + this.getJSONKeyForProperty(key) + '":' + (typeof value === 'string' ? JSON.stringify(value) : value)
			}
		}
		json +='}'
		return json
	}

	// An enum has no empty value: '' is an enum that was not set, and the server refuses a request with it
	function isUnsetEnum(key){
		return this[key] === '' && this.getPropertyType !== undefined && this.getPropertyType(key) === 'enum'
	}

	function toGraphQL(){
		let list = getProperties()

		let graphQL = '{'
		let isFirst = true
		for(let i = 0; i < list.length; i++){
			let key = list[i]
			if (!isArrayValueValid(key, this[key])){
				return ''
			}
			if ((this[key] == null && this._internal.containsInRemoved(key)) || isUnsetEnum(key)){
				continue
			}
			if (!isFirst) graphQL += ','
			isFirst = false
			if(typeof this[key] === 'object'){
				if (Array.isArray(this[key])){
					graphQL +=  this.getJSONKeyForProperty(key) + ':'

					graphQL += "["

					for (let j = 0; j < this[key].length; j++){
						if (j != 0){
							graphQL += ", "
						}

						if (typeof this[key][j] === "string"){
							let data = this[key][j]

							data = data.replace(/\\/g, "\\\\")
							data = data.replace(/\"/g, "\\\"")
							data = data.replace(/\r/g, "\\r")
							data = data.replace(/\n/g, "\\n")
							data = data.replace(/\t/g, "\\t")

							graphQL += "\"" + data + "\""
						}
						else if(typeof this[key][j] === "object" && this[key][j] instanceof BaseClass) {
							graphQL += this[key][j].toGraphQL()
						}
						else{
							graphQL += this[key][j]
						}
					}

					graphQL += "]"
				}
				else if (this[key] !== null){
					let serializedValue = this[key].toGraphQL()
					if (serializedValue === ''){
						return ''
					}
					graphQL += this.getJSONKeyForProperty(key) + ':' + serializedValue
				}
				else{
					graphQL += this.getJSONKeyForProperty(key) + ':null'
				}
			} else {
				let value = this[key]
				if (value === undefined){
					value = null
				}

				graphQL += this.getJSONKeyForProperty(key) + ':';
				if (typeof this[key] === 'string'){
					let data = this[key];

					data = data.replace(/\\/g,"\\\\")
					data = data.replace(/\"/g,"\\\"")
					data = data.replace(/\r/g,"\\r")
					data = data.replace(/\n/g,"\\n")
					data = data.replace(/\t/g,"\\t")

					graphQL += '"'
					graphQL += data
					graphQL += '"'
				}
				else{
					graphQL += value
				}
			}
		}
		graphQL +='}'
		return graphQL
	}

	function fromJSON(json){
		let obj;
		try {
			obj = JSON.parse(escapeSpecialChars(json));
		} catch (e){
			console.error(e);
			return false;
		}

		return fromObject(obj)
	}

	function escapeSpecialChars(jsonString){
		return jsonString.replace(/\n/g, "\\n")
		.replace(/\r/g, "\\r")
		.replace(/\t/g, "\\t")
		.replace(/\f/g, "\\f");
	}

	// The objects of a list, nothing for another value
	function getRows(value){
		let rows = []
		if (value && value.getItemsCount){
			for (let i = 0; i < value.count; i++){
				rows.push(value.get(i).item)
			}
		}

		return rows
	}

	// The objects fromObject() made are children of this object: replaced ones would stay as long as it lives.
	// An object that was put into another list has another owner and stays
	function destroyCreatedObjects(objects){
		for (let object of objects){
			if (object && object._internal && object._internal.isCreatedByOwner && object.owner === this){
				object.destroy()
			}
		}
	}

	// Stops at the first difference
	function hasOtherRows(model, rows){
		if (model.count !== rows.length){
			return true
		}

		for (let i = 0; i < rows.length; i++){
			let row = model.get(i).item
			if (!row || !rows[i]){
				if (row || rows[i]){
					return true
				}
			}
			else if (!rows[i].isEqualWithModel(row)){
				return true
			}
		}

		return false
	}

	// Nobody knows a new object yet: the changes that fill it are not collected
	function fillNewObject(object, sourceObject){
		object.enableNotifications = false
		let retVal = object.fromObject(sourceObject)
		object.enableNotifications = true

		return retVal
	}

	function fromObject(sourceObject){
		for(let key in sourceObject){
			let propertyId = "m_" + key[0].toLowerCase() + key.slice(1, key.length)
			if (!isArrayValueValid(propertyId, sourceObject[key])){
				return false
			}
		}

		// A transaction the caller has started is the caller's to end
		let isOwnTransaction = !this._internal.isTransaction
		if (isOwnTransaction){
			beginChanges()
		}
	
		for(let objKey of this.getProperties()){
			let jsonKey = this.getJSONKeyForProperty(objKey)
			if (jsonKey in sourceObject){
				continue
			}
			if (isArrayRequired(objKey)){
				continue
			}
	
			let currentVal = this[objKey]
			let currentType = typeof currentVal
	
			if(currentVal !== null && currentType === "object"){
				destroyCreatedObjects(getRows(currentVal))
				if (currentVal.clear){
					currentVal.clear()
				}
				if (currentVal.destroy){
					currentVal.destroy()
				}
				this[objKey] = null
			}
		}
	
		for(let key in sourceObject){
			let _key = "m_" + key[0].toLowerCase() + key.slice(1, key.length)
	
			if(sourceObject[key] === null){
				let currentVal = this[_key]
				// An int property takes no null, the other scalar types make their default of it
				this[_key] = typeof currentVal === "number" ? 0 : null
				if (currentVal && typeof currentVal === "object"){
					destroyCreatedObjects(getRows(currentVal))
					destroyCreatedObjects([currentVal])
				}
			}
			else if(typeof sourceObject[key] === "object"){
				if(Array.isArray(sourceObject[key])){
					let component = this.createComponent(_key)
					let model = this[_key]
					let isNewModel = false
					let previousRows = getRows(model)
	
					if(model){
						if(model.clear){
							model.clear()
						}
					}
					else{
						if(component){
							// Owner is attached only after filling, so filling does not report a model change
							model = Qt.createComponent('BaseModel.qml').createObject(this)
							isNewModel = true
						}
					}
	
					if(component){
						for(let sourceObjectInner of sourceObject[key]){
							if (sourceObjectInner === null){
								model.append({ item: null })
								continue
							}
							let sourceTypename
							if(sourceObjectInner['__typename']){
								sourceTypename = sourceObjectInner['__typename']
							}
							let obj = this.createElement(_key, sourceTypename).createObject(this)
							if (!fillNewObject(obj, sourceObjectInner)){
								obj.destroy()
								if (isNewModel){
									model.destroy()
								}
								destroyCreatedObjects(previousRows)
								if (isOwnTransaction){
									endChanges()
								}
								return false
							}
							model.append({ item: obj })
							obj.owner = this
							obj._internal.isCreatedByOwner = true
							obj.connectProperties()
						}

						if (isNewModel){
							this[_key] = model
							model.owner = this
						}
						else if (this.enableNotifications && hasOtherRows(model, previousRows)){
							// The property keeps its list, so nothing else tells that the content is another one
							this._internal.internalModelChanged(_key, this)
						}
						destroyCreatedObjects(previousRows)
					}
					else{
						this[_key] = sourceObject[key]
					}
				}
				else{
					let obj
					let isNewObj = false
					let sourceTypename = sourceObject[key]['__typename']
					let currentObj = this[_key]
					// A union property may get an object of another type, the old one cannot take its fields
					if(!currentObj || sourceTypename && currentObj.__typename && currentObj.__typename !== sourceTypename){
						let component = this.createComponent(_key, sourceTypename)
						if(component){
							obj = component.createObject(this)
							isNewObj = true
							if (currentObj && obj.__typename === currentObj.__typename){
								// Not a union: the object in use stays
								obj.destroy()
								obj = currentObj
								isNewObj = false
							}
						}
						else{
							console.log("component error", _key, sourceTypename, JSON.stringify(sourceObject))
						}
					}
					else{
						obj = currentObj
					}
	
					if(obj){
						if (!(isNewObj ? fillNewObject(obj, sourceObject[key]) : obj.fromObject(sourceObject[key]))){
							if (isOwnTransaction){
								endChanges()
							}
							return false
						}
						this[_key] = obj
						obj.owner = this
						obj.connectProperties()
						if (isNewObj){
							obj._internal.isCreatedByOwner = true
							destroyCreatedObjects([currentObj])
						}
					}
				}
			}
			else{
				if(key !== '__typename'){
					this[_key] = sourceObject[key]
				}
			}

			this._internal.removeAt(_key)
		}
	
		if (isOwnTransaction){
			endChanges()
		}
		finished()
	
		return true
	}
}
