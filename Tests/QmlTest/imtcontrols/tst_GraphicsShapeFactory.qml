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

	function init(){
		layer.clear()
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
		verify(annulus.equalAngles)
	}

	function test_annulusSegment(){
		// i2d::CAnnulusSegment from 0 to PI/2 (radians, increasing)
		let shapes = createShapes('[{"__typename":"AnnulusSegmentShape","annulusSegment":{"center":{"x":0,"y":0},'
					+ '"innerRadius":1,"outerRadius":2,"beginAngle":0,"endAngle":' + (Math.PI / 2) + '}}]')

		compare(shapes.length, 1)
		let segment = shapes[0]
		fuzzyCompare(segment.startAngle, 90, 0.0001)
		fuzzyCompare(segment.endAngle, 0, 0.0001)
		verify(segment.isInsideAngles(45))
		verify(!segment.isInsideAngles(180))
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

		compare(shapes.length, 2)
		verify(shapes[0].isMultiColor !== undefined)
		verify(shapes[1].isMultiColor === undefined)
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

		compare(shapes.length, 2)
		compare(shapes[0].shapeMatrix.xTranslation(), 10)
		compare(shapes[0].shapeMatrix.yTranslation(), 20)
		compare(shapes[1].shapeMatrix.xTranslation(), 110)
		compare(shapes[1].shapeMatrix.yTranslation(), 220)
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
}
