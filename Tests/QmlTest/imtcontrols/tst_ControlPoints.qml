import QtQuick 2.12
import QtTest 1.12
import imtcontrols 1.0
import imt2dPaintSystemSdl 1.0

// Tickers and editing of the shapes as in iview (CInteractiveShapeBase, CInteractiveViewLayer, CRectangleShape)
TestCase {
	id: testCase

	name: "ControlPoints"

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

	GraphicsCalibration2d {
		id: calibration
	}

	property var rectangle: null

	// The rectangle (100, 50) - (300, 150) of the model in the active layer of the view
	function createRectangle(attributesJson){
		let json = '{"shapes":[{"__typename":"Rectangle2dShape","rectangle2d":{"topLeft":{"x":100,"y":50},"bottomRight":{"x":300,"y":150}}'
		if(attributesJson !== undefined){
			json += ',"attributes":' + attributesJson
		}
		json += '}]}'

		verify(graphicsModel.createFromJson(json))
		verify(factoryManager.createShape(getRectangleItem(), graphicsView.getActiveLayer()))
		let layer = graphicsView.getActiveLayer()

		return layer.shapeModel[layer.shapeModel.length - 1]
	}

	function getRectangleItem(){
		return graphicsModel.m_shapes.get(0).item
	}

	function setScale(scale){
		graphicsView.canvasAlias.scaleCoeff = scale
		graphicsView.deltaX = 0
		graphicsView.deltaY = 0
		graphicsView.canvasAlias.setViewMatrixParams()
	}

	function init(){
		factoryManager.releaseShapes(graphicsView.getActiveLayer())
		graphicsView.restrictSelect = false
		graphicsView.restrictMove = false
		graphicsView.tickerFocusedShape = null
		graphicsView.isShapeDragActive = false
		calibration.chain = []
		setScale(1)
		rectangle = createRectangle()
	}

	function test_rectangleTouchedOnEdges(){
		compare(rectangle.getTouchState(Qt.point(200, 50)), rectangle.touchDraggable)
		compare(rectangle.getTouchState(Qt.point(300, 100)), rectangle.touchDraggable)
		// Within the logical line width of 4 pixels
		compare(rectangle.getTouchState(Qt.point(200, 53)), rectangle.touchDraggable)
		compare(rectangle.getTouchState(Qt.point(200, 55)), rectangle.touchNone)
		// The inner area is not touched (CRectangleShape::IsTouched)
		compare(rectangle.getTouchState(Qt.point(200, 100)), rectangle.touchNone)
		compare(rectangle.getTouchState(Qt.point(20, 20)), rectangle.touchNone)
	}

	function test_cornerTickersOnlyWhenSelected(){
		compare(rectangle.getTouchState(Qt.point(104, 54)), rectangle.touchNone)

		rectangle.isSelected = true
		compare(rectangle.getTouchState(Qt.point(100, 50)), rectangle.touchTicker)
		// The ticker box reaches 5 pixels from the corner
		compare(rectangle.getTouchState(Qt.point(105, 55)), rectangle.touchTicker)
		compare(rectangle.getTouchState(Qt.point(106, 50)), rectangle.touchDraggable)
		compare(rectangle.getTouchState(Qt.point(300, 150)), rectangle.touchTicker)
	}

	function test_lineWidthFollowsZoom(){
		setScale(2)

		// The edge y = 50 is at y = 100 on the screen; 4 screen pixels are 2 logical units
		compare(rectangle.getTouchState(Qt.point(300, 103)), rectangle.touchDraggable)
		compare(rectangle.getTouchState(Qt.point(300, 105)), rectangle.touchNone)
	}

	function test_lineWidthWithCalibration(){
		// The calibration doubles the logical units: the edge y = 50 is drawn at y = 100
		calibration.chain = [{"type": "affine", "transform": [2, 0, 0, 2, 0, 0]}]
		rectangle.calibration = calibration

		fuzzyCompare(rectangle.getLocalLineWidth(Qt.point(300, 100)), 2, 1e-9)
		compare(rectangle.getTouchState(Qt.point(300, 103)), rectangle.touchDraggable)
		compare(rectangle.getTouchState(Qt.point(300, 105)), rectangle.touchNone)

		rectangle.calibration = null
	}

	function test_notEditablePosition(){
		rectangle.isEditablePosition = false
		rectangle.isSelected = true

		compare(rectangle.getTouchState(Qt.point(200, 50)), rectangle.touchInactive)
		verify(!rectangle.onTickerMouseButton(Qt.point(100, 50), true))
	}

	function test_cornerCannotPassOppositeSides(){
		rectangle.isSelected = true

		verify(rectangle.onTickerMouseButton(Qt.point(300, 150), true))
		compare(rectangle.editNode, rectangle.cornerRightBottom)
		verify(rectangle.isTickerDragActive)

		verify(rectangle.onTickerMouseMove(Qt.point(320, 170)))
		compare(rectangle.width, 220)
		compare(rectangle.height, 120)

		// Beyond the left and top side: the corner stops there
		verify(rectangle.onTickerMouseMove(Qt.point(50, 20)))
		compare(rectangle.points[0].x, 100)
		compare(rectangle.width, 0)
		compare(rectangle.height, 0)

		// It follows again from where it stopped (CRectangleShape keeps the offset to the reference)
		verify(rectangle.onTickerMouseMove(Qt.point(120, 70)))
		compare(rectangle.width, 20)
		compare(rectangle.height, 20)

		// The end of the drag writes the model
		verify(!rectangle.onTickerMouseButton(Qt.point(120, 70), false))
		verify(!rectangle.isTickerDragActive)
		compare(getRectangleItem().m_rectangle2d.m_bottomRight.m_x, 120)
		compare(getRectangleItem().m_rectangle2d.m_bottomRight.m_y, 70)
		compare(getRectangleItem().m_rectangle2d.m_topLeft.m_x, 100)
	}

	function test_otherCorners(){
		rectangle.isSelected = true

		verify(rectangle.onTickerMouseButton(Qt.point(100, 50), true))
		compare(rectangle.editNode, rectangle.cornerLeftTop)
		rectangle.onTickerMouseMove(Qt.point(90, 40))
		compare(rectangle.points[0], Qt.point(90, 40))
		compare(rectangle.getRight(), 300)
		compare(rectangle.getBottom(), 150)
		rectangle.onTickerMouseButton(Qt.point(90, 40), false)

		verify(rectangle.onTickerMouseButton(Qt.point(300, 40), true))
		compare(rectangle.editNode, rectangle.cornerRightTop)
		rectangle.onTickerMouseMove(Qt.point(310, 60))
		compare(rectangle.getRight(), 310)
		compare(rectangle.getTop(), 60)
		compare(rectangle.getLeft(), 90)
		rectangle.onTickerMouseButton(Qt.point(310, 60), false)

		verify(rectangle.onTickerMouseButton(Qt.point(90, 150), true))
		compare(rectangle.editNode, rectangle.cornerLeftBottom)
		rectangle.onTickerMouseMove(Qt.point(95, 160))
		compare(rectangle.getLeft(), 95)
		compare(rectangle.getBottom(), 160)
		compare(rectangle.getTop(), 60)
		rectangle.onTickerMouseButton(Qt.point(95, 160), false)

		// Not on a ticker: the shape does not take the mouse
		verify(!rectangle.onTickerMouseButton(Qt.point(200, 60), true))
		compare(rectangle.editNode, rectangle.cornerNone)
	}

	function test_mouseSelectsAndDragsAtEdge(){
		// An unselected shape touched on its edge becomes selected and is dragged at once
		mousePress(graphicsView, 200, 50)
		verify(rectangle.isSelected)
		verify(graphicsView.isShapeDragActive)

		mouseMove(graphicsView, 215, 60, -1, Qt.LeftButton)
		mouseMove(graphicsView, 230, 70, -1, Qt.LeftButton)
		compare(rectangle.points[0], Qt.point(130, 70))
		// Not yet in the model
		compare(getRectangleItem().m_rectangle2d.m_topLeft.m_x, 100)

		mouseRelease(graphicsView, 230, 70)
		verify(!graphicsView.isShapeDragActive)
		compare(getRectangleItem().m_rectangle2d.m_topLeft.m_x, 130)
		compare(getRectangleItem().m_rectangle2d.m_topLeft.m_y, 70)
		compare(getRectangleItem().m_rectangle2d.m_bottomRight.m_x, 330)
		verify(rectangle.isSelected)
	}

	function test_mouseDragsCorner(){
		rectangle.isSelected = true

		mousePress(graphicsView, 300, 150)
		compare(graphicsView.tickerFocusedShape, rectangle)

		mouseMove(graphicsView, 330, 170, -1, Qt.LeftButton)
		mouseMove(graphicsView, 350, 200, -1, Qt.LeftButton)
		mouseRelease(graphicsView, 350, 200)

		compare(graphicsView.tickerFocusedShape, null)
		compare(getRectangleItem().m_rectangle2d.m_bottomRight.m_x, 350)
		compare(getRectangleItem().m_rectangle2d.m_bottomRight.m_y, 200)
		compare(getRectangleItem().m_rectangle2d.m_topLeft.m_x, 100)
		compare(getRectangleItem().m_rectangle2d.m_topLeft.m_y, 50)
	}

	function test_mouseInsideDoesNotSelect(){
		mousePress(graphicsView, 200, 100)
		mouseRelease(graphicsView, 200, 100)
		verify(!rectangle.isSelected)

		rectangle.isSelected = true
		mousePress(graphicsView, 20, 250)
		mouseRelease(graphicsView, 20, 250)
		verify(!rectangle.isSelected)
	}

	function test_restrictSelect(){
		graphicsView.restrictSelect = true

		mousePress(graphicsView, 200, 50)
		mouseRelease(graphicsView, 200, 50)
		verify(!rectangle.isSelected)
	}

	function test_editingFlagsFromAttributes(){
		// Without ShapeAttributes: editable as in iview
		verify(rectangle.isEditablePosition)

		factoryManager.releaseShapes(graphicsView.getActiveLayer())
		let fixedRectangle = createRectangle('{"isEditablePosition":false}')
		verify(!fixedRectangle.isEditablePosition)

		// The flag is missing: the default
		factoryManager.releaseShapes(graphicsView.getActiveLayer())
		let otherRectangle = createRectangle('{"layer":"active"}')
		verify(otherRectangle.isEditablePosition)

		// A change of the model
		getRectangleItem().m_attributes.m_isEditablePosition = false
		getRectangleItem().m_attributes._internal.removeAt("m_isEditablePosition")
		otherRectangle.updateFromModel()
		verify(!otherRectangle.isEditablePosition)
	}

	function test_tickerDrawing(){
		// The ticker types of IColorSchema and the boxes of CColorSchemaBase
		compare(DesignScheme.tickerMove, 6)
		compare(DesignScheme.tickerCheckboxOff, 13)
		let box = DesignScheme.getTickerBox(DesignScheme.tickerMove)
		compare(box.left, -5)
		compare(box.right, 6)
		box = DesignScheme.getTickerBox(DesignScheme.tickerSmall)
		compare(box.left, -3)
		compare(box.right, 4)
		verify(DesignScheme.isInsideTicker(Qt.point(15, 15), Qt.point(10, 10), DesignScheme.tickerMove))
		verify(!DesignScheme.isInsideTicker(Qt.point(16, 10), Qt.point(10, 10), DesignScheme.tickerMove))
		verify(!DesignScheme.isInsideTicker(Qt.point(4, 10), Qt.point(10, 10), DesignScheme.tickerMove))
	}

	function test_segmentDistance(){
		// i2d::CLine2d::GetDistance: outside the segment the distance to the nearest end point
		compare(AnalyticGeometry.distanceBetweenPointAndSegment2d(Qt.point(5, 3), Qt.point(0, 0), Qt.point(10, 0)), 3)
		compare(AnalyticGeometry.distanceBetweenPointAndSegment2d(Qt.point(13, 4), Qt.point(0, 0), Qt.point(10, 0)), 5)
		compare(AnalyticGeometry.distanceBetweenPointAndSegment2d(Qt.point(-3, -4), Qt.point(0, 0), Qt.point(10, 0)), 5)
	}
}
