import QtQuick 2.12
import QtTest 1.12
import imtcontrols 1.0
import imt2dPaintSystemSdl 1.0

// Editing of polygons and polylines as iview::CPolygonShape and CPolylineShape (CRectControlledShapeBase frame,
// node editing in the edit modes of the view)
TestCase {
	id: testCase

	name: "PolygonShapeEditing"

	width: 400
	height: 300
	when: windowShown

	// TestCase itself is invisible: the view needs a visible parent to get mouse events
	Component {
		id: graphicsViewComp

		GraphicsView {
			width: 400
			height: 300
		}
	}

	property var graphicsView: null

	function initTestCase(){
		graphicsView = graphicsViewComp.createObject(testCase.parent)
		verify(graphicsView)
		waitForRendering(graphicsView)
	}

	function cleanupTestCase(){
		if(graphicsView){
			factoryManager.releaseShapes(graphicsView.getActiveLayer())
			graphicsView.destroy()
			graphicsView = null
		}
	}

	GraphicsModel {
		id: graphicsModel
	}

	GraphicsShapeFactoryManager {
		id: factoryManager

		graphicsViewItem: testCase.graphicsView
	}

	property var polygon: null

	// The square (100, 50) - (300, 150) as a closed polygon, or the given points
	function createPolygon(pointsJson, isClosed){
		let json = '{"shapes":[{"__typename":"Polygon2dShape","polygon2d":{"points":'
				+ (pointsJson !== undefined ? pointsJson : '[{"x":100,"y":50},{"x":300,"y":50},{"x":300,"y":150},{"x":100,"y":150}]')
				+ ',"isClosed":' + (isClosed === false ? 'false' : 'true') + '}}]}'

		verify(graphicsModel.createFromJson(json))
		verify(factoryManager.createShape(getItem(), graphicsView.getActiveLayer()))
		let layer = graphicsView.getActiveLayer()

		return layer.shapeModel[layer.shapeModel.length - 1]
	}

	function getItem(){
		return graphicsModel.m_shapes.get(0).item
	}

	function getModelPoint(index){
		let point = getItem().m_polygon2d.m_points.get(index).item

		return Qt.point(point.m_x, point.m_y)
	}

	function getModelPointCount(){
		return getItem().m_polygon2d.m_points.count
	}

	function setEditMode(mode){
		graphicsView.isSelectionMode = mode === 0
		graphicsView.isPointsEditMode = mode === 1
		graphicsView.isPointsAdditionMode = mode === 2
		graphicsView.isPointsDeletionMode = mode === 3
	}

	function comparePoint(actual, expected){
		fuzzyCompare(actual.x, expected.x, 1e-6)
		fuzzyCompare(actual.y, expected.y, 1e-6)
	}

	function init(){
		factoryManager.releaseShapes(graphicsView.getActiveLayer())
		graphicsView.tickerFocusedShape = null
		graphicsView.isShapeDragActive = false
		graphicsView.isTickerPressHandled = false
		graphicsView.canvasAlias.scaleCoeff = 1
		graphicsView.deltaX = 0
		graphicsView.deltaY = 0
		graphicsView.canvasAlias.setViewMatrixParams()
		setEditMode(0)
		polygon = createPolygon()
	}

	function cleanup(){
		setEditMode(0)
	}

	function test_editModeOfView(){
		// iview::CViewBase starts with EM_NONE
		compare(polygon.getEditMode(), polygon.editModeNone)
		setEditMode(1)
		compare(polygon.getEditMode(), polygon.editModeMove)
		setEditMode(2)
		compare(polygon.getEditMode(), polygon.editModeAdd)
		setEditMode(3)
		compare(polygon.getEditMode(), polygon.editModeRemove)
	}

	function test_touchedOnSegments(){
		verify(!polygon.isPolyline)
		compare(polygon.getTouchState(Qt.point(200, 50)), polygon.touchDraggable)
		compare(polygon.getTouchState(Qt.point(100, 100)), polygon.touchDraggable)
		compare(polygon.getTouchState(Qt.point(200, 100)), polygon.touchNone)

		polygon.isAreaTouchAllowed = true
		compare(polygon.getTouchState(Qt.point(200, 100)), polygon.touchArea)
	}

	function test_frameNodes(){
		// CPolygonShape::EnsureValidNodes: castAxis (1, 0), its orthogonal (0, -1)
		let nodes = polygon.calcNodes(polygon.getParallTransform())
		comparePoint(nodes[polygon.nodeNode1], Qt.point(100, 150))
		comparePoint(nodes[polygon.nodeNode2], Qt.point(300, 150))
		comparePoint(nodes[polygon.nodeNode3], Qt.point(300, 50))
		comparePoint(nodes[polygon.nodeNode4], Qt.point(100, 50))
		comparePoint(nodes[polygon.nodeCenter], Qt.point(200, 100))
		comparePoint(nodes[polygon.nodeMiddle23], Qt.point(300, 100))
		comparePoint(nodes[polygon.nodeRotation1], Qt.point(200, 125))
		comparePoint(nodes[polygon.nodeRotation2], Qt.point(150, 100))

		// The tickers only on the selected shape
		compare(polygon.getTouchState(Qt.point(200, 125)), polygon.touchNone)
		polygon.isSelected = true
		compare(polygon.getTouchState(Qt.point(200, 125)), polygon.touchTicker)
		compare(polygon.getTouchState(Qt.point(150, 100)), polygon.touchTicker)
		compare(polygon.getTouchState(Qt.point(300, 100)), polygon.touchTicker)
		// The line from the center to a rotation ticker belongs to the frame
		compare(polygon.getTouchState(Qt.point(200, 110)), polygon.touchDraggable)

		// Without rotation no rotation ticker (the line to it is still part of the frame, as in IsParallTouched)
		polygon.isEditableRotation = false
		compare(polygon.getTouchState(Qt.point(200, 125)), polygon.touchDraggable)
		compare(polygon.findMouseMode(Qt.point(200, 125)), polygon.mouseModeNone)
	}

	function test_frameScalesWidth(){
		polygon.isSelected = true

		verify(polygon.onTickerMouseButton(Qt.point(300, 100), true, Qt.LeftButton))
		compare(polygon.mouseMode, polygon.mouseModeWidth1)

		verify(polygon.onTickerMouseMove(Qt.point(350, 100)))
		comparePoint(polygon.points[0], Qt.point(100, 50))
		comparePoint(polygon.points[1], Qt.point(350, 50))
		comparePoint(polygon.points[2], Qt.point(350, 150))

		// Only the component along the axis counts
		verify(polygon.onTickerMouseMove(Qt.point(400, 130)))
		comparePoint(polygon.points[1], Qt.point(400, 50))

		polygon.onTickerMouseButton(Qt.point(400, 130), false, Qt.LeftButton)
		comparePoint(getModelPoint(1), Qt.point(400, 50))
		comparePoint(getModelPoint(3), Qt.point(100, 150))
	}

	function test_frameScalesProportionally(){
		polygon.isSelected = true

		verify(polygon.onTickerMouseButton(Qt.point(300, 50), true, Qt.LeftButton))
		compare(polygon.mouseMode, polygon.mouseModeSize3)

		// About the opposite corner (100, 150), twice the distance
		verify(polygon.onTickerMouseMove(Qt.point(500, -50)))
		comparePoint(polygon.points[0], Qt.point(100, -50))
		comparePoint(polygon.points[1], Qt.point(500, -50))
		comparePoint(polygon.points[2], Qt.point(500, 150))
		comparePoint(polygon.points[3], Qt.point(100, 150))
	}

	function test_frameRotates(){
		polygon.isSelected = true

		verify(polygon.onTickerMouseButton(Qt.point(200, 125), true, Qt.LeftButton))
		compare(polygon.mouseMode, polygon.mouseModeRotation1)

		// The direction from the center (200, 100) turns from (0, 1) to (1, 0)
		verify(polygon.onTickerMouseMove(Qt.point(225, 100)))
		comparePoint(polygon.points[0], Qt.point(150, 200))
		comparePoint(polygon.points[1], Qt.point(150, 0))
		comparePoint(polygon.points[2], Qt.point(250, 0))
		// The frame turns with the shape
		comparePoint(polygon.castAxis, Qt.point(0, -1))

		polygon.onTickerMouseButton(Qt.point(225, 100), false, Qt.LeftButton)
		comparePoint(getModelPoint(1), Qt.point(150, 0))
	}

	function test_proportionalScaledHasNoSideTickers(){
		polygon.isSelected = true
		polygon.isProportionalScaled = true

		compare(polygon.getTouchState(Qt.point(300, 100)), polygon.touchDraggable)
		compare(polygon.getTouchState(Qt.point(300, 50)), polygon.touchTicker)
	}

	function test_moveNodes(){
		setEditMode(1)

		// Node tickers also on the unselected shape; the segments are not draggable
		compare(polygon.getTouchState(Qt.point(300, 150)), polygon.touchTicker)
		compare(polygon.getTouchState(Qt.point(200, 50)), polygon.touchInactive)
		verify(!polygon.isDraggable())

		polygon.isAlwaysMovable = true
		compare(polygon.getTouchState(Qt.point(200, 50)), polygon.touchDraggable)
		verify(polygon.isDraggable())
		polygon.isAlwaysMovable = false

		polygon.isSelected = true
		verify(polygon.onTickerMouseButton(Qt.point(302, 148), true, Qt.LeftButton))
		compare(polygon.referenceIndex, 2)
		verify(polygon.onTickerMouseMove(Qt.point(322, 168)))
		comparePoint(polygon.points[2], Qt.point(320, 170))
		compare(getModelPoint(2).x, 300)

		polygon.onTickerMouseButton(Qt.point(322, 168), false, Qt.LeftButton)
		comparePoint(getModelPoint(2), Qt.point(320, 170))
	}

	function test_addNodes(){
		setEditMode(2)
		polygon.isSelected = true

		compare(polygon.getTouchState(Qt.point(200, 50)), polygon.touchTicker)

		// The middle of the first segment: a new node there, dragged at once
		verify(polygon.onTickerMouseButton(Qt.point(200, 50), true, Qt.LeftButton))
		compare(polygon.points.length, 5)
		comparePoint(polygon.points[1], Qt.point(200, 50))
		verify(polygon.onTickerMouseMove(Qt.point(200, 30)))
		comparePoint(polygon.points[1], Qt.point(200, 30))
		polygon.onTickerMouseButton(Qt.point(200, 30), false, Qt.LeftButton)
		compare(getModelPointCount(), 5)
		comparePoint(getModelPoint(1), Qt.point(200, 30))

		// The segment from the last to the first node: appended
		verify(polygon.onTickerMouseButton(Qt.point(100, 100), true, Qt.LeftButton))
		compare(polygon.points.length, 6)
		comparePoint(polygon.points[5], Qt.point(100, 100))
		polygon.onTickerMouseButton(Qt.point(100, 100), false, Qt.LeftButton)

		polygon.isEditableNodes = false
		compare(polygon.getTouchState(Qt.point(200, 150)), polygon.touchInactive)
		verify(!polygon.onTickerMouseButton(Qt.point(200, 150), true, Qt.LeftButton))
	}

	function test_removeNodes(){
		setEditMode(3)
		polygon.isSelected = true

		compare(polygon.getTouchState(Qt.point(300, 50)), polygon.touchTicker)
		verify(polygon.onTickerMouseButton(Qt.point(300, 50), true, Qt.LeftButton))
		compare(polygon.points.length, 3)
		verify(!polygon.isTickerDragActive)
		compare(getModelPointCount(), 3)
		comparePoint(getModelPoint(1), Qt.point(300, 150))
	}

	function test_openPolyline(){
		factoryManager.releaseShapes(graphicsView.getActiveLayer())
		let polyline = createPolygon('[{"x":100,"y":50},{"x":200,"y":100},{"x":300,"y":50}]', false)

		verify(polyline.isPolyline)
		verify(!polyline.isClosed)
		compare(polyline.getSegmentsCount(), 2)
		compare(polyline.getTouchState(Qt.point(150, 75)), polyline.touchDraggable)
		// No segment from the last to the first node
		compare(polyline.getTouchState(Qt.point(200, 50)), polyline.touchNone)

		// Edit mode add: the ends are extended
		setEditMode(2)
		polyline.isSelected = true
		compare(polyline.getTouchState(Qt.point(300, 50)), polyline.touchTicker)
		verify(polyline.onTickerMouseButton(Qt.point(300, 50), true, Qt.LeftButton))
		compare(polyline.points.length, 4)
		compare(polyline.referenceIndex, 3)
		polyline.onTickerMouseMove(Qt.point(350, 20))
		comparePoint(polyline.points[3], Qt.point(350, 20))
		polyline.onTickerMouseButton(Qt.point(350, 20), false, Qt.LeftButton)

		verify(polyline.onTickerMouseButton(Qt.point(100, 50), true, Qt.LeftButton))
		compare(polyline.points.length, 5)
		compare(polyline.referenceIndex, 0)
		polyline.onTickerMouseMove(Qt.point(60, 20))
		comparePoint(polyline.points[0], Qt.point(60, 20))
		comparePoint(polyline.points[1], Qt.point(100, 50))
		polyline.onTickerMouseButton(Qt.point(60, 20), false, Qt.LeftButton)
		compare(getModelPointCount(), 5)
		verify(getItem().m_polygon2d.m_isClosed === false)
	}

	function test_polylineRemoveKeepsTwoNodes(){
		factoryManager.releaseShapes(graphicsView.getActiveLayer())
		let polyline = createPolygon('[{"x":100,"y":50},{"x":200,"y":100},{"x":300,"y":50}]', false)
		setEditMode(3)
		polyline.isSelected = true

		verify(polyline.onTickerMouseButton(Qt.point(200, 100), true, Qt.LeftButton))
		compare(polyline.points.length, 2)
		verify(!polyline.onTickerMouseButton(Qt.point(100, 50), true, Qt.LeftButton))
		compare(polyline.points.length, 2)
	}

	function test_rightButtonOpensClosedPolyline(){
		factoryManager.releaseShapes(graphicsView.getActiveLayer())
		let polyline = createPolygon('[{"x":100,"y":50},{"x":200,"y":100},{"x":300,"y":50}]', false)
		polyline.isClosed = true
		compare(polyline.getTouchState(Qt.point(200, 50)), polyline.touchDraggable)

		setEditMode(3)
		polyline.isSelected = true
		verify(polyline.onTickerMouseButton(Qt.point(200, 100), true, Qt.RightButton))
		verify(!polyline.isClosed)
		compare(polyline.points.length, 3)
		comparePoint(polyline.points[0], Qt.point(200, 100))
		comparePoint(polyline.points[1], Qt.point(300, 50))
		comparePoint(polyline.points[2], Qt.point(100, 50))
		comparePoint(getModelPoint(0), Qt.point(200, 100))
	}

	function test_polylineType(){
		factoryManager.releaseShapes(graphicsView.getActiveLayer())
		verify(graphicsModel.createFromJson('{"shapes":[{"__typename":"Polyline2dShape","polyline2d":{"points":[{"x":1,"y":2},{"x":3,"y":4}]}}]}'))
		verify(factoryManager.createShape(getItem(), graphicsView.getActiveLayer()))
		let polyline = graphicsView.getActiveLayer().shapeModel[0]

		verify(polyline.isPolyline)
		verify(!polyline.isClosed)
		verify(polyline.hasTickers)
		compare(polyline.points.length, 2)
	}

	function test_mouseDragsPolygonOnSegment(){
		mousePress(graphicsView, 200, 50)
		verify(polygon.isSelected)
		verify(graphicsView.isShapeDragActive)

		mouseMove(graphicsView, 215, 60, -1, Qt.LeftButton)
		mouseMove(graphicsView, 230, 70, -1, Qt.LeftButton)
		mouseRelease(graphicsView, 230, 70)

		comparePoint(getModelPoint(0), Qt.point(130, 70))
		comparePoint(getModelPoint(2), Qt.point(330, 170))
		verify(polygon.isSelected)
	}

	function test_mouseRotatesWithFrame(){
		polygon.isSelected = true

		mousePress(graphicsView, 200, 125)
		compare(graphicsView.tickerFocusedShape, polygon)
		mouseMove(graphicsView, 215, 110, -1, Qt.LeftButton)
		mouseMove(graphicsView, 225, 100, -1, Qt.LeftButton)
		mouseRelease(graphicsView, 225, 100)

		comparePoint(getModelPoint(1), Qt.point(150, 0))
	}

	function test_mouseSelectsBeforeNodeMove(){
		setEditMode(1)

		// iview: a touched unselected shape only becomes selected
		mousePress(graphicsView, 300, 150)
		verify(polygon.isSelected)
		mouseMove(graphicsView, 320, 170, -1, Qt.LeftButton)
		mouseRelease(graphicsView, 320, 170)
		comparePoint(polygon.points[2], Qt.point(300, 150))
		verify(polygon.isSelected)

		mousePress(graphicsView, 300, 150)
		mouseMove(graphicsView, 310, 160, -1, Qt.LeftButton)
		mouseMove(graphicsView, 320, 170, -1, Qt.LeftButton)
		mouseRelease(graphicsView, 320, 170)
		comparePoint(getModelPoint(2), Qt.point(320, 170))
		verify(polygon.isSelected)
	}

	function test_mouseRemovesNode(){
		setEditMode(3)
		polygon.isSelected = true

		mouseClick(graphicsView, 300, 50)
		compare(getModelPointCount(), 3)
		verify(polygon.isSelected)
	}
}
