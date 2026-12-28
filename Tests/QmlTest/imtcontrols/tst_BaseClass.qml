import QtQuick 2.12
import QtTest 1.12
import imtcontrols 1.0
import imtbaseComplexCollectionFilterSdl 1.0

/*
	The same file runs in Qt (ImtCoreQmlTest) and in the browser runtime (Tools/JQML/v5/tests/unit/ImtQml.test.js).
*/
TestCase {
	id: testCase

	name: "BaseClass"

	property int changes: 0
	property string changedNames: ""

	GroupFilter {
		id: groupFilter

		onModelChanged: {
			testCase.changes++
			testCase.changedNames = changeSet.map(function(change){ return change.name }).join()
		}
	}

	GroupFilter {
		id: otherFilter
	}

	// Without the functions the SDL generator writes
	BaseClass {
		id: plainObject

		property string m_text: ""
		property int m_count: 0
		property real m_size: 0
		property bool m_flag: false
		property var m_values: null
		property int notSerialized: 5

		signal m_signal()

		function m_method(){
		}

		function getJSONKeyForProperty(propertyId){
			return propertyId.slice(2)
		}
	}

	Component {
		id: firstComponent

		BaseClass {
			readonly property string __typename: "First"
			property string m_a: ""
		}
	}

	Component {
		id: secondComponent

		BaseClass {
			readonly property string __typename: "Second"
			property string m_b: ""
		}
	}

	BaseClass {
		id: unionObject

		property var m_value: null

		function getJSONKeyForProperty(propertyId){
			return propertyId.slice(2)
		}

		function createComponent(propertyId, typename){
			return typename === "First" ? firstComponent : secondComponent
		}
	}

	// An input with a text and an optional enum, as the SDL generator writes it
	BaseClass {
		id: resultInput

		readonly property string __typename: "ResultInput"
		property string m_content: ""
		property string m_status: ""

		function getJSONKeyForProperty(propertyId){
			return propertyId.replace("m_", "")
		}

		function getPropertyType(propertyId){
			return propertyId === "m_status" ? "enum" : "string"
		}
	}

	readonly property string filterJson: '{"fieldFilters":['
				+ '{"__typename":"FieldFilter","fieldId":"name","filterValue":"a","filterValueType":"String","filterOperations":["Contains","Not"]},'
				+ '{"__typename":"FieldFilter","fieldId":"type","filterValue":"b","filterValueType":"String","filterOperations":["Equal"]}],'
				+ '"groupFilters":[],"logicalOperation":"And"}'

	function init(){
		verify(groupFilter.fromJSON(testCase.filterJson))
		testCase.changes = 0
		testCase.changedNames = ""
	}

	function test_propertiesWithoutTheGenerator(){
		compare(plainObject.getProperties().join(), "m_text,m_count,m_size,m_flag,m_values")
	}

	function test_propertiesOfAGeneratedType(){
		compare(groupFilter.getProperties().join(), "__typename,m_fieldFilters,m_groupFilters,m_logicalOperation")
	}

	function test_scalarValues(){
		verify(plainObject.fromJSON('{"text":"a\\"b\\\\c","count":3,"size":1.5,"flag":true,"values":["x","y"]}'))

		compare(plainObject.m_text, 'a"b\\c')
		compare(plainObject.m_count, 3)
		compare(plainObject.m_size, 1.5)
		compare(plainObject.m_flag, true)
		compare(plainObject.m_values.length, 2)
		compare(plainObject.toJson(), '{"text":"a\\"b\\\\c","count":3,"size":1.5,"flag":true,"values":["x", "y"]}')
	}

	function test_specialCharactersAreEscaped(){
		let text = 'a\nb\r\n\tc "d" \\e'
		plainObject.m_text = text

		compare(JSON.parse(plainObject.toJson()).text, text)

		verify(plainObject.fromJSON(plainObject.toJson()))
		compare(plainObject.m_text, text)
	}

	function test_equalArrays(){
		let filter = groupFilter.m_fieldFilters.get(0).item
		verify(filter.isEqualWithModel(filter.copyMe()))
		verify(groupFilter.isEqualWithModel(groupFilter.copyMe()))

		let copy = groupFilter.copyMe()
		copy.m_fieldFilters.get(0).item.m_filterOperations = ["Contains"]
		verify(!groupFilter.isEqualWithModel(copy))
	}

	// A nested object or list on one side only threw
	function test_unequalToNothing(){
		verify(!groupFilter.isEqualWithModel(null))
		verify(!groupFilter.m_fieldFilters.isEqualWithModel(null))

		let copy = groupFilter.copyMe()
		copy.m_groupFilters = null
		verify(!groupFilter.isEqualWithModel(copy))
		verify(!copy.isEqualWithModel(groupFilter))
	}

	// The rows have lists of their own, one side without
	function test_fillingRowsThatLoseAList(){
		verify(groupFilter.fromJSON('{"groupFilters":[{"fieldFilters":[],"groupFilters":[],"logicalOperation":"Or"}],"logicalOperation":"And"}'))
		testCase.changes = 0
		verify(groupFilter.fromJSON('{"groupFilters":[{"logicalOperation":"Or"}],"logicalOperation":"And"}'))
		compare(testCase.changes, 1)
		verify(groupFilter.fromJSON('{"groupFilters":[null],"logicalOperation":"And"}'))
		compare(testCase.changes, 2)
		verify(groupFilter.fromJSON('{"groupFilters":[{"logicalOperation":"Or"}],"logicalOperation":"And"}'))
		compare(testCase.changes, 3)
	}

	function test_unsetEnumIsLeftOutOfARequest(){
		compare(resultInput.toGraphQL(), '{__typename:"ResultInput",content:""}')
		let state = resultInput.toJson()

		resultInput.m_status = "Resolved"
		compare(resultInput.toGraphQL(), '{__typename:"ResultInput",content:"",status:"Resolved"}')

		verify(resultInput.fromJSON(state))
		compare(resultInput.m_status, "")
	}

	// A union property: the object of the other type replaces the old one
	function test_objectOfAnotherType(){
		verify(unionObject.fromObject({"value": {"__typename": "First", "a": "1"}}))
		let first = unionObject.m_value

		verify(unionObject.fromObject({"value": {"__typename": "First", "a": "2"}}))
		compare(unionObject.m_value, first)
		compare(unionObject.m_value.m_a, "2")

		verify(unionObject.fromObject({"value": {"__typename": "Second", "b": "3"}}))
		compare(unionObject.m_value.__typename, "Second")
		compare(unionObject.m_value.m_b, "3")
		compare(unionObject.m_value.owner, unionObject)

		// A name the property does not know as another type leaves the object in use
		let second = unionObject.m_value
		verify(unionObject.fromObject({"value": {"__typename": "Unknown", "b": "4"}}))
		compare(unionObject.m_value, second)
		compare(unionObject.m_value.m_b, "4")
	}

	// null of an int property threw and left the object half filled
	function test_nullOfScalarProperties(){
		verify(plainObject.fromJSON('{"text":"a","count":3,"size":1.5,"flag":true,"values":["x"]}'))

		verify(plainObject.fromJSON('{"count":null,"text":null,"size":null,"flag":null,"values":null}'))

		compare(plainObject.m_count, 0)
		compare(plainObject.m_text, "")
		compare(plainObject.m_size, 0)
		compare(plainObject.m_flag, false)
		compare(plainObject.m_values, null)
		verify(!plainObject._internal.isTransaction)
	}

	function test_brokenJson(){
		verify(!groupFilter.fromJSON("{broken"))
	}

	function test_fillingReportsOnce(){
		verify(groupFilter.fromJSON(testCase.filterJson.replace(/And/, "Or")))

		compare(testCase.changes, 1)
		compare(testCase.changedNames, "m_logicalOperation")
	}

	// The list object stays, only its rows are others: an undo that changes nothing else was not reported
	function test_fillingReportsOtherRows(){
		let list = groupFilter.m_fieldFilters

		verify(groupFilter.fromJSON(testCase.filterJson.replace(/"b"/, '"c"')))
		compare(groupFilter.m_fieldFilters, list)
		compare(testCase.changes, 1)
		compare(testCase.changedNames, "m_fieldFilters")

		verify(groupFilter.fromJSON(testCase.filterJson.replace(/"b"/, '"c"')))
		compare(testCase.changes, 1)

		verify(groupFilter.fromJSON('{"fieldFilters":[],"groupFilters":[],"logicalOperation":"And"}'))
		compare(testCase.changes, 2)
		compare(testCase.changedNames, "m_fieldFilters")

		verify(groupFilter.fromJSON(testCase.filterJson))
		compare(testCase.changes, 3)
	}

	property int destroyedRows: 0

	function watchRows(){
		let list = groupFilter.m_fieldFilters
		for (let i = 0; i < list.count; i++){
			list.get(i).item.Component.destruction.connect(function(){ testCase.destroyedRows++ })
		}
	}

	// The rows are children of the filled object, not of its list: replaced ones stayed as long as the object
	function test_replacedRowsAreDestroyed(){
		testCase.destroyedRows = 0
		testCase.watchRows()
		verify(groupFilter.fromJSON(testCase.filterJson))
		tryCompare(testCase, "destroyedRows", 2)
		compare(groupFilter.m_fieldFilters.get(1).item.m_fieldId, "type")

		testCase.watchRows()
		verify(groupFilter.fromJSON('{"logicalOperation":"And"}'))
		tryCompare(testCase, "destroyedRows", 4)

		verify(groupFilter.fromJSON(testCase.filterJson))
		testCase.watchRows()
		groupFilter.removeFieldFilters()
		tryCompare(testCase, "destroyedRows", 6)

		verify(groupFilter.fromJSON(testCase.filterJson))
		testCase.watchRows()
		verify(groupFilter.fromJSON('{"fieldFilters":null,"logicalOperation":"And"}'))
		tryCompare(testCase, "destroyedRows", 8)
	}

	// A row of the application and a row that went to another list are not the filled object's to destroy
	function test_foreignRowsStay(){
		let own = groupFilter.createFieldFiltersArrayElement("FieldFilter")
		own.m_fieldId = "own"
		groupFilter.m_fieldFilters.addElement(own)

		verify(otherFilter.fromJSON(testCase.filterJson))
		let moved = groupFilter.m_fieldFilters.get(0).item
		otherFilter.m_fieldFilters.addElement(moved)

		verify(groupFilter.fromJSON(testCase.filterJson))
		wait(20)

		compare(own.m_fieldId, "own")
		compare(otherFilter.m_fieldFilters.get(2).item.m_fieldId, "name")
		compare(groupFilter.m_fieldFilters.count, 2)
	}

	function test_changeOfANestedObject(){
		groupFilter.m_fieldFilters.get(1).item.m_fieldId = "other"

		compare(testCase.changes, 1)
		compare(testCase.changedNames, "m_fieldId")

		groupFilter.m_fieldFilters.get(1).item.m_fieldId = "other"
		compare(testCase.changes, 1)
	}

	function test_filledObjectsReportTheirChanges(){
		let item = groupFilter.m_fieldFilters.get(0).item

		compare(item.enableNotifications, true)
		compare(item.owner, groupFilter)
	}

	function test_disabledNotifications(){
		groupFilter.enableNotifications = false
		groupFilter.m_logicalOperation = "Or"
		groupFilter.m_fieldFilters.get(0).item.m_fieldId = "other"
		groupFilter.enableNotifications = true

		compare(testCase.changes, 0)
	}

	function test_transaction(){
		groupFilter.beginChanges()
		groupFilter.m_logicalOperation = "Or"
		groupFilter.m_fieldFilters.get(0).item.m_fieldId = "other"
		compare(testCase.changes, 0)
		groupFilter.endChanges()

		compare(testCase.changes, 1)
		compare(testCase.changedNames, "m_logicalOperation,m_fieldId")
	}

	// Filling the object inside a transaction ended the transaction of the caller
	function test_fillingInsideATransaction(){
		groupFilter.beginChanges()
		verify(groupFilter.fromJSON(testCase.filterJson.replace(/And/, "Or")))
		verify(groupFilter._internal.isTransaction)
		verify(!groupFilter.fromJSON("{broken"))
		groupFilter.m_fieldFilters.get(0).item.m_fieldId = "other"
		compare(testCase.changes, 0)
		groupFilter.endChanges()

		compare(testCase.changes, 1)
		compare(testCase.changedNames, "m_logicalOperation,m_fieldId")
	}

	function test_copy(){
		let copy = groupFilter.copyMe()
		compare(copy.toJson(), groupFilter.toJson())

		copy.m_fieldFilters.get(0).item.m_fieldId = "other"
		verify(copy.toJson() !== groupFilter.toJson())
		compare(groupFilter.m_fieldFilters.get(0).item.m_fieldId, "name")

		verify(otherFilter.copyFrom(groupFilter))
		compare(otherFilter.toJson(), groupFilter.toJson())
	}

	function test_removedKey(){
		groupFilter.removeGroupFilters()

		compare(groupFilter.m_groupFilters, null)
		verify(groupFilter.toJson().indexOf("groupFilters") < 0)

		verify(groupFilter.fromJSON(testCase.filterJson))
		verify(groupFilter.toJson().indexOf("groupFilters") > 0)
	}

	function test_missingKeysClearObjects(){
		verify(groupFilter.fromJSON('{"logicalOperation":"Or"}'))

		compare(groupFilter.m_groupFilters, null)
		compare(groupFilter.m_logicalOperation, "Or")
	}

	function test_modelElements(){
		let model = groupFilter.m_fieldFilters
		let element = model.get(0).item.copyMe()

		model.appendElement(element)
		compare(model.count, 3)
		compare(element.owner, groupFilter)
		compare(testCase.changes, 1)

		verify(model.swapItems(0, 1))
		compare(model.getData("m_fieldId", 0), "type")
		model.removeElement(0)
		compare(model.getItemsCount(), 2)
		compare(testCase.changes, 2)
	}
}
