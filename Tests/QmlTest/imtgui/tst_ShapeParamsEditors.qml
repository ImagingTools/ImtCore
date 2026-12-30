import QtQuick 2.12
import QtTest 1.12
import imtgui 1.0
import imtcontrols 1.0
import imt2dPaintSystemSdl 1.0

// The shape parameter editors of imtgui/Shapes (iqt2d::C*ParamsGuiComp): the inputs show the SDL item of the shape,
// edited values are written into it, and canvas and editor stay in step through the item
TestCase {
	id: testCase

	name: "ShapeParamsEditors"

	width: 400
	height: 600
	when: windowShown

	GraphicsModel {
		id: graphicsModel
	}

	Component {
		id: editorComp

		ShapeParamsEditor {
			width: 400
		}
	}

	// A calibration with a unit (GraphicsCalibration2d.argumentUnitName/argumentUnitFactor)
	QtObject {
		id: unitCalibration

		property string argumentUnitName: "mm"
		property real argumentUnitFactor: 10
	}

	QtObject {
		id: calibrationProvider

		function getCalibration(calibrationId){
			return calibrationId === "unitCalibration" ? unitCalibration : null
		}
	}

	GraphicsShapeFactoryManager {
		id: factoryManager
	}

	GraphicsLayer {
		id: layer
	}

	// Counts the change notifications of a shape item
	property int modelChangeCount: 0
	property var observedItem: null

	Connections {
		target: testCase.observedItem
		ignoreUnknownSignals: true
		function onModelChanged(changeSet){
			testCase.modelChangeCount++
		}
	}

	property var editor: null

	function init(){
		observedItem = null
		modelChangeCount = 0
	}

	function cleanup(){
		if(editor){
			editor.destroy()
			editor = null
		}

		factoryManager.releaseShapes(layer)
	}

	// The SDL item of the only shape of the JSON
	function createItem(shapeJson){
		verify(graphicsModel.createFromJson('{"shapes":[' + shapeJson + ']}'))

		return graphicsModel.m_shapes.get(0).item
	}

	function createEditor(shapeItem, properties){
		let editorProperties = properties ? properties : {}
		editorProperties.shapeModel = shapeItem
		editor = editorComp.createObject(testCase.parent, editorProperties)
		verify(editor)
		verify(editor.editorItem, "There is an editor for " + shapeItem.__typename)
		waitForRendering(editor)

		return editor
	}

	function findItem(item, check){
		if(!item){
			return null
		}

		if(check(item)){
			return item
		}

		for(let i = 0; i < item.children.length; i++){
			let found = findItem(item.children[i], check)
			if(found){
				return found
			}
		}

		return null
	}

	// The value input with the label; nodeIndex: the input of that node of a node list
	function findInput(label, nodeIndex){
		let found = []
		findAll(editor, function(item){ return item.label === label && item.valueKind !== undefined && item.visible }, found)
		let index = nodeIndex !== undefined ? nodeIndex : 0
		verify(found.length > index, "Input " + label + " " + index)

		return found[index]
	}

	function findAll(item, check, found){
		if(!item){
			return
		}

		if(check(item)){
			found.push(item)
		}

		for(let i = 0; i < item.children.length; i++){
			findAll(item.children[i], check, found)
		}
	}

	function enterValue(input, value){
		input.text = String(value)
		input.value = value
		input.editingFinished()
	}

	function test_editorByTypeName(){
		let checks = [
				['{"__typename":"Point2dShape","point":{"x":1,"y":2}}', "position"],
				['{"__typename":"StarShape","point":{"x":1,"y":2}}', "position"],
				['{"__typename":"Line2dShape","line":{"point1":{"x":0,"y":0},"point2":{"x":1,"y":1}}}', "line"],
				['{"__typename":"Rectangle2dShape","rectangle2d":{"topLeft":{"x":0,"y":0},"bottomRight":{"x":1,"y":1}}}', "rectangle"],
				['{"__typename":"CircleShape","circle":{"center":{"x":0,"y":0},"radius":1}}', "circle"],
				['{"__typename":"AnnulusShape","annulus":{"center":{"x":0,"y":0},"innerRadius":1,"outerRadius":2}}', "annulus"],
				['{"__typename":"Polygon2dShape","polygon2d":{"points":[{"x":0,"y":0}],"isClosed":true}}', "polygon"],
				['{"__typename":"Spline2dShape","spline2d":{"points":[{"x":0,"y":0}]}}', "polyline"],
				['{"__typename":"Parallelogram2dShape","parallelogram":{"translation":{"x":0,"y":0},"axisX":{"x":1,"y":0},"axisY":{"x":0,"y":1}}}', "parallelogram"]
			]

		for(let i = 0; i < checks.length; i++){
			createEditor(createItem(checks[i][0]))
			verify(editor.editorItem[checks[i][1]] !== undefined, checks[i][0])
			verify(editor.editorItem[checks[i][1]] !== null, checks[i][0])
			editor.destroy()
			editor = null
		}

		// No editor for a group (as in iqt2d)
		editor = editorComp.createObject(testCase.parent, {"shapeModel": createItem('{"__typename":"ShapeGroup","origin":{"x":0,"y":0},"shapes":[]}')})
		compare(editor.editorItem, null)
	}

	function test_editorCompsReplaceBuiltIn(){
		let item = createItem('{"__typename":"CircleShape","circle":{"center":{"x":0,"y":0},"radius":1}}')
		createEditor(item, {"editorComps": {"CircleShape": annulusComp}})
		verify(editor.editorItem.annulus !== undefined)
	}

	Component {
		id: annulusComp

		AnnulusParamsEditor {}
	}

	function test_circleTwoWay(){
		let item = createItem('{"__typename":"CircleShape","circle":{"center":{"x":10,"y":20},"radius":5}}')
		createEditor(item)

		compare(findInput("Center X").value, 10)
		compare(findInput("Center Y").value, 20)
		compare(findInput("Radius").value, 5)

		enterValue(findInput("Center X"), 15)
		compare(item.m_circle.m_center.m_x, 15)

		// A change of the model is shown
		item.m_circle.m_radius = 7
		compare(findInput("Radius").value, 7)
	}

	function test_unchangedValueIsNotWritten(){
		let item = createItem('{"__typename":"CircleShape","circle":{"center":{"x":10,"y":20},"radius":5}}')
		createEditor(item)
		observedItem = item

		findInput("Radius").editingFinished()
		compare(modelChangeCount, 0)

		enterValue(findInput("Radius"), 6)
		compare(modelChangeCount, 1)
		compare(item.m_circle.m_radius, 6)
	}

	function test_readOnly(){
		let item = createItem('{"__typename":"CircleShape","circle":{"center":{"x":10,"y":20},"radius":5}}')
		createEditor(item, {"readOnly": true})

		verify(findInput("Radius").readOnly)
		enterValue(findInput("Radius"), 6)
		compare(item.m_circle.m_radius, 5)
	}

	function test_unitOfTheCalibration(){
		let item = createItem('{"__typename":"CircleShape","circle":{"center":{"x":1,"y":2},"radius":0.5}}')
		createEditor(item, {"calibration": unitCalibration})

		// The display factor of the unit and its name
		let radiusInput = findInput("Radius")
		compare(radiusInput.name, "Radius [mm]")
		compare(radiusInput.value, 5)
		compare(findInput("Center X").value, 10)

		enterValue(radiusInput, 25)
		fuzzyCompare(item.m_circle.m_radius, 2.5, 1e-12)
	}

	function test_unitByCalibrationId(){
		let item = createItem('{"__typename":"Point2dShape","point":{"x":3,"y":4},"attributes":{"calibrationId":"unitCalibration"}}')
		createEditor(item, {"calibrationProvider": calibrationProvider})

		compare(editor.editorItem.unitName, "mm")
		compare(findInput("X").value, 30)
		compare(findInput("Y").name, "Y [mm]")
	}

	function test_defaultUnit(){
		let item = createItem('{"__typename":"Point2dShape","point":{"x":3,"y":4}}')
		createEditor(item, {"defaultUnitName": "px"})

		compare(findInput("X").name, "X [px]")
		compare(findInput("X").value, 3)
	}

	function test_rectangleSides(){
		let item = createItem('{"__typename":"Rectangle2dShape","rectangle2d":{"topLeft":{"x":1,"y":2},"bottomRight":{"x":4,"y":6}}}')
		createEditor(item)

		compare(findInput("Left").value, 1)
		compare(findInput("Top").value, 2)
		compare(findInput("Right").value, 4)
		compare(findInput("Bottom").value, 6)

		enterValue(findInput("Right"), 9)
		compare(item.m_rectangle2d.m_bottomRight.m_x, 9)
	}

	function test_annulusSegmentAngles(){
		let item = createItem('{"__typename":"AnnulusSegmentShape","annulusSegment":{"center":{"x":0,"y":0},'
					+ '"innerRadius":1,"outerRadius":2,"beginAngle":0,"endAngle":' + (Math.PI / 2) + '}}')
		createEditor(item)
		observedItem = item

		// Radians in the model, degrees in the editor
		compare(findInput("End angle").value, 90)
		compare(findInput("End angle").name, "End angle [°]")

		// Unchanged in the shown decimal places: the angle of the model is kept
		enterValue(findInput("End angle"), 90)
		compare(modelChangeCount, 0)

		enterValue(findInput("Begin angle"), 45)
		fuzzyCompare(item.m_annulusSegment.m_beginAngle, Math.PI / 4, 1e-12)
	}

	function test_orientedCircle(){
		let item = createItem('{"__typename":"OrientedCircleShape","orientedCircle":{"center":{"x":1,"y":2},"radius":3,"isOrientedOutside":false}}')
		createEditor(item)

		compare(findInput("Radius").value, 3)
		verify(editor.editorItem.isOriented)
		verify(!editor.editorItem.isOrientedOutside)

		editor.editorItem.setOrientedOutside(true)
		verify(item.m_orientedCircle.m_isOrientedOutside)

		item.m_orientedCircle.m_isOrientedOutside = false
		verify(!editor.editorItem.isOrientedOutside)
	}

	function test_polygonNodes(){
		let item = createItem('{"__typename":"Polygon2dShape","polygon2d":{"points":[{"x":1,"y":1},{"x":5,"y":1},{"x":5,"y":4}],"isClosed":true}}')
		createEditor(item)
		let nodeList = editor.editorItem.nodeList
		verify(nodeList)

		compare(nodeList.nodeCount, 3)
		compare(findInput("X", 1).value, 5)
		compare(findInput("Y", 2).value, 4)

		enterValue(findInput("Y", 2), 8)
		compare(item.m_polygon2d.m_points.get(2).item.m_y, 8)

		// Without a selected node a node at (0, 0) is appended
		verify(nodeList.insertNode())
		compare(item.m_polygon2d.m_points.count, 4)
		compare(item.m_polygon2d.m_points.get(3).item.m_x, 0)
		compare(nodeList.nodeCount, 4)

		// Before the selected node
		nodeList.currentNodeIndex = 1
		verify(nodeList.insertNode())
		compare(item.m_polygon2d.m_points.count, 5)
		compare(item.m_polygon2d.m_points.get(1).item.m_x, 0)
		compare(item.m_polygon2d.m_points.get(2).item.m_x, 5)

		// The selected node is removed
		nodeList.currentNodeIndex = 1
		verify(nodeList.removeNode())
		compare(item.m_polygon2d.m_points.count, 4)
		compare(item.m_polygon2d.m_points.get(1).item.m_x, 5)
		compare(nodeList.currentNodeIndex, -1)
		verify(!nodeList.removeNode())

		// Closed and open (CPolylineParamsGuiComp: open/close line)
		verify(editor.editorItem.isClosed)
		editor.editorItem.setClosed(false)
		verify(!item.m_polygon2d.m_isClosed)
	}

	function test_nodesAddedOnTheCanvasAreShown(){
		let item = createItem('{"__typename":"Polyline2dShape","polyline2d":{"points":[{"x":1,"y":1},{"x":5,"y":1}]}}')
		createEditor(item)
		let nodeList = editor.editorItem.nodeList

		let point = item.m_polyline2d.createPointsArrayElement()
		point.m_x = 7
		point.m_y = 9
		item.m_polyline2d.m_points.appendElement(point)

		compare(nodeList.nodeCount, 3)
		compare(findInput("X", 2).value, 7)
	}

	function test_tubePolylineNodes(){
		let item = createItem('{"__typename":"TubePolyline2dShape","tubePolyline2d":{"nodes":['
					+ '{"point":{"x":0,"y":0},"tubeMin":-2,"tubeMax":3},{"point":{"x":10,"y":0},"tubeMin":-4,"tubeMax":5}],"isClosed":false}}')
		createEditor(item)
		let nodeList = editor.editorItem.nodeList

		compare(nodeList.nodeCount, 2)
		compare(findInput("X", 1).value, 10)
		compare(findInput("Tube min", 0).value, -2)
		compare(findInput("Tube max", 1).value, 5)

		enterValue(findInput("Tube max", 0), 6)
		compare(item.m_tubePolyline2d.m_nodes.get(0).item.m_tubeMax, 6)

		// A new node has the tube range of i2d::CTubeNode
		verify(nodeList.insertNode())
		let node = item.m_tubePolyline2d.m_nodes.get(2).item
		compare(node.m_tubeMin, -10)
		compare(node.m_tubeMax, 10)
		compare(node.m_point.m_x, 0)

		editor.editorItem.setClosed(true)
		verify(item.m_tubePolyline2d.m_isClosed)
	}

	function test_affineTransformationReset(){
		let item = createItem('{"__typename":"AffineTransformation2dShape","transformation":{"translation":{"x":1,"y":2},'
					+ '"axisX":{"x":0,"y":2},"axisY":{"x":-2,"y":0}}}')
		createEditor(item)
		let transformation = item.m_transformation

		compare(findInput("Translation X").value, 1)

		// Unchanged translation: the transformation is kept
		findInput("Translation X").editingFinished()
		compare(transformation.m_axisX.m_y, 2)

		// CAffineTransformation2d::Reset(translation)
		enterValue(findInput("Translation X"), 4)
		compare(transformation.m_translation.m_x, 4)
		compare(transformation.m_translation.m_y, 2)
		compare(transformation.m_axisX.m_x, 1)
		compare(transformation.m_axisX.m_y, 0)
		compare(transformation.m_axisY.m_x, 0)
		compare(transformation.m_axisY.m_y, 1)

		transformation.m_axisX.m_x = 3
		verify(editor.editorItem.resetTransformation(0, 0))
		compare(transformation.m_translation.m_x, 0)
		compare(transformation.m_axisX.m_x, 1)
	}

	function test_parallelogram(){
		let item = createItem('{"__typename":"Parallelogram2dShape","parallelogram":{"translation":{"x":1,"y":2},'
					+ '"axisX":{"x":3,"y":0},"axisY":{"x":1,"y":4}}}')
		createEditor(item)

		compare(findInput("Axis Y: Y").value, 4)
		enterValue(findInput("Axis X: X"), 6)
		compare(item.m_parallelogram.m_axisX.m_x, 6)
	}

	// Canvas and editor change the same SDL item
	function test_syncWithCanvasShape(){
		let item = createItem('{"__typename":"CircleShape","circle":{"center":{"x":10,"y":20},"radius":5}}')
		verify(factoryManager.createShape(item, layer))
		let shape = layer.shapeModel[0]
		createEditor(item)

		// Editor -> canvas
		enterValue(findInput("Radius"), 8)
		compare(shape.radius, 8)

		// Canvas -> editor (a drag ends with updateModel)
		shape.radius = 12
		shape.updateModel()
		compare(item.m_circle.m_radius, 12)
		compare(findInput("Radius").value, 12)
	}

	function test_polygonNodeInsertedInEditorReachesCanvas(){
		let item = createItem('{"__typename":"Polygon2dShape","polygon2d":{"points":[{"x":1,"y":1},{"x":5,"y":1},{"x":5,"y":4}],"isClosed":true}}')
		verify(factoryManager.createShape(item, layer))
		let shape = layer.shapeModel[0]
		createEditor(item)

		verify(editor.editorItem.nodeList.insertNode())
		compare(shape.points.length, 4)
		compare(shape.points[3].x, 0)
	}
}
