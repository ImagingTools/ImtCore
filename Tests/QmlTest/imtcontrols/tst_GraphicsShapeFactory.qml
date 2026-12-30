import QtQuick 2.12
import QtTest 1.12
import imtcontrols 1.0
import imt2dPaintSystemSdl 1.0

TestCase {
	id: testCase

	name: "GraphicsShapeFactory"

	GraphicsShapeFactoryManager {
		id: factoryManager
	}

	GraphicsLayer {
		id: layer
	}

	GraphicsModel {
		id: graphicsModel
	}

	// A view with an active and a background layer for the manager that creates the shapes itself
	Item {
		id: viewStub

		property var layerModel: [backgroundStubLayer, activeStubLayer]

		function getLayer(layerId){
			for(let i = 0; i < layerModel.length; i++){
				if(layerModel[i].layerId == layerId){
					return layerModel[i]
				}
			}

			return null
		}

		function createLayer(layerId){
			return null
		}

		function getActiveLayer(){
			return activeStubLayer
		}

		function requestPaint(){
		}
	}

	GraphicsLayer {
		id: activeStubLayer

		layerId: "active"
	}

	GraphicsLayer {
		id: backgroundStubLayer

		layerId: "background"
	}

	GraphicsShapeFactoryManager {
		id: viewFactoryManager

		graphicsViewItem: viewStub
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

	function init(){
		viewFactoryManager.sdlShapeModel = null
		viewFactoryManager.releaseShapes(activeStubLayer)
		viewFactoryManager.releaseShapes(backgroundStubLayer)
		factoryManager.releaseShapes(layer)
		observedItem = null
		modelChangeCount = 0
	}

	function getShapeItem(index){
		return graphicsModel.m_shapes.get(index).item
	}

	// Creates the shapes of a GraphicsModel given as JSON in the layer
	function createShapes(shapesJson){
		verify(graphicsModel.createFromJson('{"shapes":' + shapesJson + '}'))

		let shapes = graphicsModel.m_shapes
		for(let i = 0; i < shapes.count; i++){
			verify(factoryManager.createShape(shapes.get(i).item, layer))
		}

		return layer.shapeModel
	}

	function test_circle(){
		let shapes = createShapes('[{"__typename":"CircleShape","circle":{"center":{"x":10,"y":20},"radius":5},'
					+ '"painter":{"stroke":{"color":{"Color":"#ff0000"},"alpha":51,"width":3},"fill":{"color":{"Color":"#00ff00"}}}}]')

		compare(shapes.length, 1)
		let circle = shapes[0]
		compare(circle.center.x, 10)
		compare(circle.center.y, 20)
		compare(circle.radius, 5)
		compare(circle.borderColor, "#ff0000")
		compare(circle.color, "#00ff00")
		compare(circle.borderWidth, 3)
		fuzzyCompare(circle.penAlpha, 0.2, 0.0001)
		compare(circle.brashAlpha, 1)
		compare(circle.getBoundingBoxWidth(), 10)
		compare(circle.getBoundingBoxHeight(), 10)
	}

	function test_annulus(){
		let shapes = createShapes('[{"__typename":"AnnulusShape","annulus":{"center":{"x":1,"y":2},"innerRadius":3,"outerRadius":4}}]')

		compare(shapes.length, 1)
		let annulus = shapes[0]
		compare(annulus.center.x, 1)
		compare(annulus.center.y, 2)
		compare(annulus.innerRadius, 3)
		compare(annulus.outerRadius, 4)
		verify(!annulus.isSegment)
		verify(annulus.hasTickers)
	}

	function test_annulusSegment(){
		// i2d::CAnnulusSegment from 0 to PI/2 (radians, increasing)
		let shapes = createShapes('[{"__typename":"AnnulusSegmentShape","annulusSegment":{"center":{"x":0,"y":0},'
					+ '"innerRadius":1,"outerRadius":2,"beginAngle":0,"endAngle":' + (Math.PI / 2) + '}}]')

		compare(shapes.length, 1)
		// iview::CAnnulusSegmentShape keeps the angles of the model
		let segment = shapes[0]
		verify(segment.isSegment)
		compare(segment.beginAngle, 0)
		fuzzyCompare(segment.endAngle, Math.PI / 2, 1e-9)
	}

	function test_lineUsesStrokeColor(){
		let shapes = createShapes('[{"__typename":"Line2dShape","line":{"point1":{"x":0,"y":0},"point2":{"x":5,"y":6}},'
					+ '"painter":{"stroke":{"color":{"Color":"#0000ff"},"widthF":2.5},"fill":{"color":{"Color":"#ffffff"}}}}]')

		compare(shapes.length, 1)
		let line = shapes[0]
		compare(line.points.length, 2)
		compare(line.points[1].x, 5)
		compare(line.points[1].y, 6)
		compare(line.color, "#0000ff")
		compare(line.lineWidth, 2.5)
	}

	function test_openPolygonIsPolyline(){
		let shapes = createShapes('[{"__typename":"Polygon2dShape","polygon2d":{"points":[{"x":0,"y":0},{"x":1,"y":0},{"x":1,"y":1}],"isClosed":false}},'
					+ '{"__typename":"Polygon2dShape","polygon2d":{"points":[{"x":0,"y":0},{"x":1,"y":0},{"x":1,"y":1}],"isClosed":true}}]')

		// iview::CPolylineShape and CPolygonShape
		compare(shapes.length, 2)
		verify(shapes[0].isPolyline)
		verify(!shapes[0].isClosed)
		verify(!shapes[1].isPolyline)
		compare(shapes[1].points.length, 3)
	}

	function test_point(){
		let shapes = createShapes('[{"__typename":"Point2dShape","point":{"x":7,"y":8},"painter":{"stroke":{"color":{"Color":"#123456"}}}}]')

		compare(shapes.length, 1)
		compare(shapes[0].center.x, 7)
		compare(shapes[0].center.y, 8)
		compare(shapes[0].color, "#123456")
	}

	function test_shapeGroup(){
		let shapes = createShapes('[{"__typename":"ShapeGroup","origin":{"x":10,"y":20},"shapes":['
					+ '{"__typename":"CircleShape","circle":{"center":{"x":1,"y":2},"radius":1}},'
					+ '{"__typename":"ShapeGroup","origin":{"x":100,"y":200},"shapes":['
					+ '{"__typename":"CircleShape","circle":{"center":{"x":3,"y":4},"radius":1}}]}]}]')

		// The summed origins of the groups are the origin of the shape; the shape matrix stays the identity
		compare(shapes.length, 2)
		compare(shapes[0].origin.x, 10)
		compare(shapes[0].origin.y, 20)
		compare(shapes[1].origin.x, 110)
		compare(shapes[1].origin.y, 220)
		verify(LinearAlgebra.isIdentityMatrix(shapes[1].shapeMatrix.matrix))
		compare(shapes[1].center.x, 3)
	}

	function test_withoutPainterKeepsDefaults(){
		let shapes = createShapes('[{"__typename":"Rectangle2dShape","rectangle2d":{"topLeft":{"x":1,"y":2},"bottomRight":{"x":4,"y":6}}}]')

		compare(shapes.length, 1)
		let rectangle = shapes[0]
		compare(rectangle.points[0].x, 1)
		compare(rectangle.width, 3)
		compare(rectangle.height, 4)
		compare(rectangle.penAlpha, 1)
		compare(rectangle.brashAlpha, 1)
	}

	function test_unknownType(){
		verify(!factoryManager.createShape({"__typename": "UnknownShape"}, layer))
		compare(layer.shapeModel.length, 0)
	}

	// Phase 1: the shapes are bound to their SDL items

	function test_shapeIsBoundToItem(){
		let shapes = createShapes('[{"__typename":"CircleShape","circle":{"center":{"x":10,"y":20},"radius":5}}]')

		compare(shapes[0].shapeModel, getShapeItem(0))
		verify(shapes[0].shapeFactory !== null)
	}

	function test_modelToShape(){
		let shapes = createShapes('[{"__typename":"CircleShape","circle":{"center":{"x":10,"y":20},"radius":5}},'
					+ '{"__typename":"Polygon2dShape","polygon2d":{"points":[{"x":0,"y":0},{"x":1,"y":0},{"x":1,"y":1}],"isClosed":true}}]')

		getShapeItem(0).m_circle.m_radius = 9
		getShapeItem(0).m_circle.m_center.m_x = 15
		compare(shapes[0].radius, 9)
		compare(shapes[0].center.x, 15)

		getShapeItem(1).m_polygon2d.m_points.get(2).item.m_y = 4
		compare(shapes[1].points[2].y, 4)
	}

	function test_shapeToModel(){
		let shapes = createShapes('[{"__typename":"CircleShape","circle":{"center":{"x":10,"y":20},"radius":5}}]')
		let item = getShapeItem(0)
		observedItem = item

		shapes[0].center = Qt.point(30, 40)
		shapes[0].radius = 7
		shapes[0].updateModel()

		compare(item.m_circle.m_center.m_x, 30)
		compare(item.m_circle.m_center.m_y, 40)
		compare(item.m_circle.m_radius, 7)
		// One notification for the whole edit
		compare(modelChangeCount, 1)
		// The write-back does not change the shape
		compare(shapes[0].center.x, 30)
	}

	function test_unchangedShapeDoesNotChangeModel(){
		let shapes = createShapes('[{"__typename":"Rectangle2dShape","rectangle2d":{"topLeft":{"x":1,"y":2},"bottomRight":{"x":4,"y":6}}},'
					+ '{"__typename":"AnnulusSegmentShape","annulusSegment":{"center":{"x":0,"y":0},'
					+ '"innerRadius":1,"outerRadius":2,"beginAngle":-0.5,"endAngle":7}}]')

		observedItem = getShapeItem(0)
		shapes[0].updateModel()
		compare(modelChangeCount, 0)

		// Angles outside 0..2*PI stay as they are in the model
		observedItem = getShapeItem(1)
		shapes[1].updateModel()
		compare(modelChangeCount, 0)
		compare(getShapeItem(1).m_annulusSegment.m_beginAngle, -0.5)
		compare(getShapeItem(1).m_annulusSegment.m_endAngle, 7)
	}

	function test_rectangleToModel(){
		let shapes = createShapes('[{"__typename":"Rectangle2dShape","rectangle2d":{"topLeft":{"x":1,"y":2},"bottomRight":{"x":4,"y":6}}}]')
		let rectangle2d = getShapeItem(0).m_rectangle2d

		shapes[0].points = [Qt.point(11, 12)]
		shapes[0].width = 5
		shapes[0].updateModel()

		compare(rectangle2d.m_topLeft.m_x, 11)
		compare(rectangle2d.m_topLeft.m_y, 12)
		compare(rectangle2d.m_bottomRight.m_x, 16)
		compare(rectangle2d.m_bottomRight.m_y, 16)
	}

	function test_annulusSegmentToModel(){
		let shapes = createShapes('[{"__typename":"AnnulusSegmentShape","annulusSegment":{"center":{"x":0,"y":0},'
					+ '"innerRadius":1,"outerRadius":2,"beginAngle":0,"endAngle":' + (Math.PI / 2) + '}}]')
		let segment = getShapeItem(0).m_annulusSegment

		shapes[0].endAngle = Math.PI
		shapes[0].updateModel()

		compare(segment.m_beginAngle, 0)
		fuzzyCompare(segment.m_endAngle, Math.PI, 1e-9)
	}

	function test_polygonPointCountToModel(){
		let shapes = createShapes('[{"__typename":"Polygon2dShape","polygon2d":{"points":[{"x":0,"y":0},{"x":1,"y":0},{"x":1,"y":1}],"isClosed":true}}]')
		let points = getShapeItem(0).m_polygon2d.m_points

		shapes[0].points = [Qt.point(0, 0), Qt.point(2, 0), Qt.point(2, 2), Qt.point(0, 2)]
		shapes[0].updateModel()
		compare(points.count, 4)
		compare(points.get(3).item.m_x, 0)
		compare(points.get(3).item.m_y, 2)
		compare(points.get(1).item.m_x, 2)

		shapes[0].points = [Qt.point(5, 5), Qt.point(6, 5)]
		shapes[0].updateModel()
		compare(points.count, 2)
		compare(points.get(1).item.m_x, 6)
	}

	function test_shapeGroupWritesLocalCoordinates(){
		let shapes = createShapes('[{"__typename":"ShapeGroup","origin":{"x":10,"y":20},"shapes":['
					+ '{"__typename":"Point2dShape","point":{"x":1,"y":2}}]}]')
		let point = getShapeItem(0).m_shapes.get(0).item.m_point

		shapes[0].center = Qt.point(3, 4)
		shapes[0].updateModel()

		// The origin of the group is not written into the point
		compare(point.m_x, 3)
		compare(point.m_y, 4)
		compare(shapes[0].origin.x, 10)
	}

	function test_releasedShapeIsUnbound(){
		let shapes = createShapes('[{"__typename":"CircleShape","circle":{"center":{"x":10,"y":20},"radius":5}}]')
		let circle = shapes[0]

		factoryManager.releaseShapes(layer)
		compare(layer.shapeModel.length, 0)
		compare(circle.shapeModel, null)

		getShapeItem(0).m_circle.m_radius = 9
		compare(circle.radius, 5)
	}

	function test_layerFromAttributes(){
		verify(graphicsModel.createFromJson('{"shapes":['
					+ '{"__typename":"CircleShape","circle":{"center":{"x":1,"y":1},"radius":1},"attributes":{"layer":"background"}},'
					+ '{"__typename":"CircleShape","circle":{"center":{"x":2,"y":2},"radius":1}},'
					+ '{"__typename":"CircleShape","circle":{"center":{"x":3,"y":3},"radius":1},"attributes":{"layer":"unknown"}}]}'))

		viewFactoryManager.sdlShapeModel = graphicsModel.m_shapes
		compare(backgroundStubLayer.shapeModel.length, 1)
		compare(backgroundStubLayer.shapeModel[0].center.x, 1)
		// No layer: the active layer (an interactive shape, iview::CInteractiveShapeBase); a layer type the view does not
		// connect shapes to: the shape is not created (iview::CViewBase::ConnectShape)
		compare(activeStubLayer.shapeModel.length, 1)
		compare(activeStubLayer.shapeModel[0].center.x, 2)

		// Creating the shapes again does not add them twice
		viewFactoryManager.updateShapes()
		compare(backgroundStubLayer.shapeModel.length, 1)
		compare(activeStubLayer.shapeModel.length, 1)
	}

	function test_itemsAddedOrRemoved(){
		verify(graphicsModel.createFromJson('{"shapes":['
					+ '{"__typename":"CircleShape","circle":{"center":{"x":1,"y":1},"radius":1}},'
					+ '{"__typename":"CircleShape","circle":{"center":{"x":2,"y":2},"radius":1}}]}'))

		viewFactoryManager.sdlShapeModel = graphicsModel.m_shapes
		compare(activeStubLayer.shapeModel.length, 2)

		graphicsModel.m_shapes.removeElement(0)
		tryVerify(function(){ return activeStubLayer.shapeModel.length === 1 })
		compare(activeStubLayer.shapeModel[0].center.x, 2)
	}
}
