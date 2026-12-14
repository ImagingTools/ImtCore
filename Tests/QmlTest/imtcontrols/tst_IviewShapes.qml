import QtQuick 2.12
import QtTest 1.12
import imtcontrols 1.0
import imt2dPaintSystemSdl 1.0

// The shapes of iview without an earlier QML counterpart: CStarShape, COrientedCircleShape, CSplineShape,
// CParallelogramShape, CAffineTransformation2dShape, CTubePolylineShape and the tool CDistanceToolShape
TestCase {
	id: testCase

	name: "IviewShapes"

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

	GraphicsModel {
		id: graphicsModel
	}

	GraphicsShapeFactoryManager {
		id: factoryManager

		graphicsViewItem: testCase.graphicsView
	}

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

	function init(){
		factoryManager.releaseShapes(graphicsView.getActiveLayer())
		graphicsView.isDistanceMeasureToolActive = false
		graphicsView.isPointsEditMode = false
		graphicsView.isPointsAdditionMode = false
		graphicsView.isPointsDeletionMode = false
		graphicsView.keyModifiers = 0
		graphicsView.tickerFocusedShape = null
		graphicsView.isShapeDragActive = false
		graphicsView.isTickerPressHandled = false
		graphicsView.canvasAlias.scaleCoeff = 1
		graphicsView.deltaX = 0
		graphicsView.deltaY = 0
		graphicsView.canvasAlias.setViewMatrixParams()
	}

	function createShape(shapeJson){
		verify(graphicsModel.createFromJson('{"shapes":[' + shapeJson + ']}'))
		verify(factoryManager.createShape(getItem(), graphicsView.getActiveLayer()))
		let layer = graphicsView.getActiveLayer()

		return layer.shapeModel[layer.shapeModel.length - 1]
	}

	function getItem(){
		return graphicsModel.m_shapes.get(0).item
	}

	function point2d(x, y){
		return '{"x":' + x + ',"y":' + y + '}'
	}

	// Star

	function test_star(){
		let star = createShape('{"__typename":"StarShape","point":' + point2d(100, 100) + '}')
		verify(star.hasTickers)

		// CStarShape is touched and moved as CPinShape
		compare(star.getTouchState(Qt.point(100, 100)), star.touchTicker)
		compare(star.getTouchState(Qt.point(110, 100)), star.touchNone)

		star.isSelected = true
		verify(star.onTickerMouseButton(Qt.point(101, 101), true, Qt.LeftButton))
		verify(star.onTickerMouseMove(Qt.point(121, 111)))
		star.onTickerMouseButton(Qt.point(121, 111), false, Qt.LeftButton)
		compare(getItem().m_point.m_x, 120)
		compare(getItem().m_point.m_y, 110)
	}

	// Oriented circle

	function test_orientedCircle(){
		let circle = createShape('{"__typename":"OrientedCircleShape","orientedCircle":{"center":' + point2d(200, 150)
								 + ',"radius":50,"isOrientedOutside":false}}')

		verify(circle.isOrientationVisible)
		verify(!circle.isOrientedOutside)

		// Edited as the circle (COrientedCircleShape derives from CCircleShape)
		circle.isSelected = true
		verify(circle.onTickerMouseButton(Qt.point(250, 150), true, Qt.LeftButton))
		verify(circle.onTickerMouseMove(Qt.point(270, 150)))
		circle.onTickerMouseButton(Qt.point(270, 150), false, Qt.LeftButton)
		compare(getItem().m_orientedCircle.m_radius, 70)
		compare(getItem().m_orientedCircle.m_isOrientedOutside, false)
	}

	// Spline

	function createSpline(){
		return createShape('{"__typename":"Spline2dShape","spline2d":{"points":[' + point2d(100, 100) + ','
						   + point2d(200, 200) + ',' + point2d(300, 100) + ']}}')
	}

	function test_splineSegments(){
		let spline = createSpline()
		verify(spline.isPolyline)
		verify(!spline.isClosed)

		// i2d::CSpline::CalcAllSegments: the end nodes have the coefficient 0, the middle one -100 * 4 / 15
		let segments = spline.getSplineSegments()
		compare(segments.length, 2)
		fuzzyCompare(segments[0].a.y, -400 / 15, 1e-9)
		fuzzyCompare(segments[0].c.y, 100 + 400 / 15, 1e-9)
		let end = spline.getPointInSegment(segments[0], 1)
		fuzzyCompare(end.x, 200, 1e-9)
		fuzzyCompare(end.y, 200, 1e-9)

		// CSplineShape::GetSegmentMiddle: the point of the curve at 0.5
		let middle = spline.getSegmentMiddle(0)
		fuzzyCompare(middle.x, 150, 1e-9)
		fuzzyCompare(middle.y, 160, 1e-9)
	}

	function test_splineTouch(){
		let spline = createSpline()

		// CSplineShape::IsCurveTouched: on the curve, not on the straight line between the nodes
		compare(spline.getTouchState(Qt.point(150, 160)), spline.touchDraggable)
		compare(spline.getTouchState(Qt.point(150, 150)), spline.touchNone)
		compare(spline.getTouchState(Qt.point(250, 160)), spline.touchDraggable)
	}

	function test_splineInsert(){
		let spline = createSpline()
		spline.isSelected = true
		graphicsView.isPointsAdditionMode = true

		// The insert ticker of a segment is at the middle of the curve
		verify(spline.onTickerMouseButton(Qt.point(150, 160), true, Qt.LeftButton))
		compare(spline.points.length, 4)
		fuzzyCompare(spline.points[1].x, 150, 1e-9)
		fuzzyCompare(spline.points[1].y, 160, 1e-9)
		spline.onTickerMouseButton(Qt.point(150, 160), false, Qt.LeftButton)
		compare(getItem().m_spline2d.m_points.count, 4)
	}

	// Parallelogram

	function createParallelogram(attributes){
		return createShape('{"__typename":"Parallelogram2dShape","parallelogram":{"translation":' + point2d(100, 100)
						   + ',"axisX":' + point2d(100, 0) + ',"axisY":' + point2d(0, 50) + '}'
						   + (attributes ? ',"attributes":' + attributes : '') + '}')
	}

	function test_parallelogramTouch(){
		let parallelogram = createParallelogram()

		// The defaults of CParallelogramShape
		verify(parallelogram.isEditableRotation)
		verify(parallelogram.isEditableWidth)
		verify(parallelogram.isEditableHeight)
		verify(!parallelogram.isEditableAngle)
		verify(parallelogram.isProportionalScaled)

		compare(parallelogram.getTouchState(Qt.point(150, 101)), parallelogram.touchDraggable)
		compare(parallelogram.getTouchState(Qt.point(199, 125)), parallelogram.touchDraggable)
		compare(parallelogram.getTouchState(Qt.point(150, 125)), parallelogram.touchNone)

		// The tickers only when selected; node 11 has none
		parallelogram.isSelected = true
		compare(parallelogram.findEditNode(Qt.point(100, 150)), parallelogram.node12)
		compare(parallelogram.findEditNode(Qt.point(200, 100)), parallelogram.node21)
		compare(parallelogram.findEditNode(Qt.point(200, 150)), parallelogram.node22)
		compare(parallelogram.findEditNode(Qt.point(100, 100)), parallelogram.nodeNone)
		compare(parallelogram.getTouchState(Qt.point(100, 150)), parallelogram.touchTicker)
		compare(parallelogram.getTouchState(Qt.point(100, 100)), parallelogram.touchDraggable)
	}

	function test_parallelogramHeightProportional(){
		let parallelogram = createParallelogram()
		parallelogram.isSelected = true

		verify(parallelogram.onTickerMouseButton(Qt.point(100, 150), true, Qt.LeftButton))
		verify(parallelogram.onTickerMouseMove(Qt.point(100, 170)))
		parallelogram.onTickerMouseButton(Qt.point(100, 170), false, Qt.LeftButton)

		// The height follows the projection on axisY, the width is scaled with it
		let item = getItem().m_parallelogram
		fuzzyCompare(item.m_axisY.m_y, 70, 1e-9)
		fuzzyCompare(item.m_axisX.m_x, 140, 1e-9)
		compare(item.m_translation.m_x, 100)
	}

	function test_parallelogramWidth(){
		let parallelogram = createParallelogram('{"isProportionalScaled":false}')
		verify(!parallelogram.isProportionalScaled)
		parallelogram.isSelected = true

		verify(parallelogram.onTickerMouseButton(Qt.point(200, 100), true, Qt.LeftButton))
		verify(parallelogram.onTickerMouseMove(Qt.point(250, 130)))
		parallelogram.onTickerMouseButton(Qt.point(250, 130), false, Qt.LeftButton)

		let item = getItem().m_parallelogram
		fuzzyCompare(item.m_axisX.m_x, 150, 1e-9)
		fuzzyCompare(item.m_axisX.m_y, 0, 1e-9)
		fuzzyCompare(item.m_axisY.m_y, 50, 1e-9)
	}

	function test_parallelogramRotation(){
		let parallelogram = createParallelogram()
		parallelogram.isSelected = true

		// The diagonal (100, 50) is turned to (-50, 100): 90 degrees
		verify(parallelogram.onTickerMouseButton(Qt.point(200, 150), true, Qt.LeftButton))
		verify(parallelogram.onTickerMouseMove(Qt.point(50, 200)))
		parallelogram.onTickerMouseButton(Qt.point(50, 200), false, Qt.LeftButton)

		let item = getItem().m_parallelogram
		fuzzyCompare(item.m_axisX.m_x, 0, 1e-9)
		fuzzyCompare(item.m_axisX.m_y, 100, 1e-9)
		fuzzyCompare(item.m_axisY.m_x, -50, 1e-9)
		fuzzyCompare(item.m_axisY.m_y, 0, 1e-9)
		compare(item.m_translation.m_y, 100)
	}

	function test_parallelogramNotEditableRotation(){
		let parallelogram = createParallelogram('{"isEditableRotation":false}')
		parallelogram.isSelected = true

		compare(parallelogram.findEditNode(Qt.point(200, 150)), parallelogram.nodeNone)
		verify(!parallelogram.onTickerMouseButton(Qt.point(200, 150), true, Qt.LeftButton))
	}

	function test_mouseDragsParallelogram(){
		let parallelogram = createParallelogram()

		mousePress(graphicsView, 150, 100)
		verify(parallelogram.isSelected)
		verify(graphicsView.isShapeDragActive)
		mouseMove(graphicsView, 155, 103, -1, Qt.LeftButton)
		mouseMove(graphicsView, 160, 105, -1, Qt.LeftButton)
		mouseRelease(graphicsView, 160, 105)

		let item = getItem().m_parallelogram
		compare(item.m_translation.m_x, 110)
		compare(item.m_translation.m_y, 105)
		compare(item.m_axisX.m_x, 100)
	}

	// Affine transformation

	function createAffineTransformation(activePoints){
		return createShape('{"__typename":"AffineTransformation2dShape","transformation":{"translation":' + point2d(100, 200)
						   + ',"axisX":' + point2d(1, 0) + ',"axisY":' + point2d(0, 1) + '}'
						   + (activePoints !== undefined ? ',"activeControlPoints":' + activePoints : '') + '}')
	}

	function test_affineTouch(){
		let shape = createAffineTransformation()
		compare(shape.activeControlPoints, shape.allPoints)

		// The control points of the transformed system: origin, end of X, end of Y (Y up), corner, middle
		compare(shape.getTouchState(Qt.point(100, 200)), shape.touchDraggable)
		compare(shape.getTouchState(Qt.point(200, 200)), shape.touchDraggable)
		compare(shape.getTouchState(Qt.point(100, 100)), shape.touchDraggable)
		compare(shape.getTouchState(Qt.point(200, 100)), shape.touchDraggable)
		compare(shape.getTouchState(Qt.point(150, 150)), shape.touchDraggable)
		compare(shape.getTouchState(Qt.point(150, 180)), shape.touchNone)
	}

	function test_affineInactivePoints(){
		let shape = createAffineTransformation(1)
		compare(shape.activeControlPoints, 1)
		compare(shape.getTouchState(Qt.point(100, 200)), shape.touchDraggable)
		compare(shape.getTouchState(Qt.point(200, 200)), shape.touchNone)
	}

	function test_affineScaleAndMove(){
		let shape = createAffineTransformation()

		shape.beginLogDrag(Qt.point(200, 200))
		compare(shape.currentPoint, shape.point2)
		shape.setLogDragPosition(Qt.point(250, 200))
		fuzzyCompare(shape.axisX.x, 1.5, 1e-9)
		fuzzyCompare(shape.axisY.y, 1, 1e-9)

		shape.beginLogDrag(Qt.point(100, 200))
		compare(shape.currentPoint, shape.point1)
		shape.setLogDragPosition(Qt.point(110, 190))
		shape.endDrag()

		let item = getItem().m_transformation
		compare(item.m_translation.m_x, 110)
		compare(item.m_translation.m_y, 190)
		fuzzyCompare(item.m_axisX.m_x, 1.5, 1e-9)
	}

	function test_affineRotation(){
		let shape = createAffineTransformation()

		// Point 5 at (150, 150): from -45 to +45 degrees around the origin (ACF never changes the angle here)
		shape.beginLogDrag(Qt.point(150, 150))
		compare(shape.currentPoint, shape.point5)
		shape.setLogDragPosition(Qt.point(150, 250))
		fuzzyCompare(shape.axisX.x, 0, 1e-9)
		fuzzyCompare(shape.axisX.y, 1, 1e-9)
		fuzzyCompare(shape.axisY.x, -1, 1e-9)
		fuzzyCompare(shape.axisY.y, 0, 1e-9)
	}

	// Tube polyline

	function tubeNode(x, y, tubeMin, tubeMax){
		return '{"point":' + point2d(x, y) + ',"tubeMin":' + tubeMin + ',"tubeMax":' + tubeMax + '}'
	}

	function createTube(){
		return createShape('{"__typename":"TubePolyline2dShape","tubePolyline2d":{"nodes":[' + tubeNode(100, 100, -10, 10) + ','
						   + tubeNode(200, 100, -20, 30) + ',' + tubeNode(300, 100, -20, 5) + '],"isClosed":false}}')
	}

	function test_tubeBorders(){
		let tube = createTube()
		compare(tube.points.length, 3)
		compare(tube.tubeRanges[2].min, -20)

		// The knee vector of a horizontal polyline is (0, -1): the left border is above for a negative minimum
		compare(tube.getLeftPosition(0), Qt.point(100, 90))
		compare(tube.getRightPosition(0), Qt.point(100, 110))
		compare(tube.getLeftPosition(2), Qt.point(300, 80))
		compare(tube.getRightPosition(2), Qt.point(300, 105))

		// The middle line and both borders are touched
		compare(tube.getTouchState(Qt.point(150, 101)), tube.touchDraggable)
		compare(tube.getTouchState(Qt.point(150, 85)), tube.touchDraggable)
		compare(tube.getTouchState(Qt.point(150, 120)), tube.touchDraggable)
		compare(tube.getTouchState(Qt.point(150, 94)), tube.touchNone)
	}

	function test_tubeRangeEditing(){
		let tube = createTube()
		tube.isSelected = true

		// In the move mode the borders have tickers
		compare(tube.findBorderTicker(Qt.point(300, 80)).index, 2)
		graphicsView.isPointsEditMode = true
		// The ticker is on the border line: CTubePolylineShape::IsTouched asks CPolylineShape first, which gives
		// TS_INACTIVE for the curve in the move mode; the view still passes the press to the selected shape
		compare(tube.getTouchState(Qt.point(300, 80)), tube.touchInactive)
		compare(tube.getTouchState(Qt.point(303, 77)), tube.touchTicker)
		verify(tube.onTickerMouseButton(Qt.point(300, 80), true, Qt.LeftButton))
		compare(tube.tubeEditMode, tube.tubeEditLeft)
		verify(tube.onTickerMouseMove(Qt.point(300, 70)))
		tube.onTickerMouseButton(Qt.point(300, 70), false, Qt.LeftButton)
		compare(getItem().m_tubePolyline2d.m_nodes.get(2).item.m_tubeMin, -30)
		compare(getItem().m_tubePolyline2d.m_nodes.get(2).item.m_tubeMax, 5)

		// With Ctrl both sides
		graphicsView.keyModifiers = Qt.ControlModifier
		verify(tube.onTickerMouseButton(Qt.point(100, 110), true, Qt.LeftButton))
		compare(tube.tubeEditMode, tube.tubeEditRight)
		verify(tube.onTickerMouseMove(Qt.point(100, 120)))
		tube.onTickerMouseButton(Qt.point(100, 120), false, Qt.LeftButton)
		compare(getItem().m_tubePolyline2d.m_nodes.get(0).item.m_tubeMin, -20)
		compare(getItem().m_tubePolyline2d.m_nodes.get(0).item.m_tubeMax, 20)
	}

	function test_tubeInsertAndRemove(){
		let tube = createTube()
		tube.isSelected = true
		graphicsView.isPointsAdditionMode = true

		// The inserted node gets the range between its neighbours
		verify(tube.onTickerMouseButton(Qt.point(150, 100), true, Qt.LeftButton))
		compare(tube.points.length, 4)
		compare(tube.points[1], Qt.point(150, 100))
		compare(tube.getTubeRange(1).min, -15)
		compare(tube.getTubeRange(1).max, 20)
		compare(tube.getTubeRange(2).min, -20)
		tube.onTickerMouseButton(Qt.point(150, 100), false, Qt.LeftButton)

		let nodes = getItem().m_tubePolyline2d.m_nodes
		compare(nodes.count, 4)
		compare(nodes.get(1).item.m_point.m_x, 150)
		compare(nodes.get(1).item.m_tubeMin, -15)
		compare(nodes.get(3).item.m_tubeMax, 5)

		// The range goes with the removed node
		graphicsView.isPointsAdditionMode = false
		graphicsView.isPointsDeletionMode = true
		verify(tube.onTickerMouseButton(Qt.point(150, 100), true, Qt.LeftButton))
		compare(tube.points.length, 3)
		compare(tube.getTubeRange(1).min, -20)
		compare(tube.getTubeRange(1).max, 30)
		compare(getItem().m_tubePolyline2d.m_nodes.count, 3)
	}

	// Distance tool

	function test_distanceTool(){
		verify(!graphicsView.distanceToolShape)
		graphicsView.isDistanceMeasureToolActive = true
		let tool = graphicsView.distanceToolShape
		verify(tool)
		compare(tool.measureState, tool.measureNone)

		// The first click sets the start, the end follows the mouse, the second click sets it
		mousePress(graphicsView, 50, 50)
		mouseRelease(graphicsView, 50, 50)
		compare(tool.measureState, tool.measureStart)
		compare(tool.point1, Qt.point(50, 50))

		mouseMove(graphicsView, 100, 50)
		mouseMove(graphicsView, 150, 50)
		compare(tool.point2, Qt.point(150, 50))

		mousePress(graphicsView, 150, 50)
		mouseRelease(graphicsView, 150, 50)
		compare(tool.measureState, tool.measureDone)
		compare(tool.getLengthText(), "100.0 px")

		// An end point is dragged at its ticker
		mousePress(graphicsView, 151, 51)
		compare(tool.dragNodeIndex, 1)
		mouseMove(graphicsView, 151, 80, -1, Qt.LeftButton)
		mouseMove(graphicsView, 150, 100, -1, Qt.LeftButton)
		mouseRelease(graphicsView, 150, 100)
		compare(tool.point2, Qt.point(150, 100))
		compare(tool.point1, Qt.point(50, 50))

		// Another button resets the tool
		mousePress(graphicsView, 200, 200, Qt.RightButton)
		mouseRelease(graphicsView, 200, 200, Qt.RightButton)
		compare(tool.measureState, tool.measureNone)

		graphicsView.isDistanceMeasureToolActive = false
		verify(!graphicsView.distanceToolShape)
	}
}
