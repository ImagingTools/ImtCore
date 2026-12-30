import QtQuick 2.12
import QtTest 1.12
import imtcontrols 1.0
import imt2dPaintSystemSdl 1.0

// Editing of circles, annuli and annulus segments as iview::CCircleShape, CAnnulusShape, CAnnulusSegmentShape
// (with the center as iview::CPinShape)
TestCase {
	id: testCase

	name: "CircleShapeEditing"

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

	// The circle at (200, 150) with the radius 50
	function createCircle(){
		return createShape('{"__typename":"CircleShape","circle":{"center":{"x":200,"y":150},"radius":50}}')
	}

	// The annulus at (200, 150) with the radii 30 and 60
	function createAnnulus(){
		return createShape('{"__typename":"AnnulusShape","annulus":{"center":{"x":200,"y":150},"innerRadius":30,"outerRadius":60}}')
	}

	// The segment of the annulus from 0 to PI / 2 (downwards on the screen)
	function createSegment(){
		return createShape('{"__typename":"AnnulusSegmentShape","annulusSegment":{"center":{"x":200,"y":150},'
						   + '"innerRadius":30,"outerRadius":60,"beginAngle":0,"endAngle":' + (Math.PI / 2) + '}}')
	}

	function test_pin(){
		let circle = createCircle()

		// CPinShape: the center is a ticker, also on the unselected shape
		compare(circle.getTouchState(Qt.point(200, 150)), circle.touchTicker)
		compare(circle.getTouchState(Qt.point(205, 155)), circle.touchTicker)
		compare(circle.getTouchState(Qt.point(200, 120)), circle.touchNone)

		circle.isSelected = true
		verify(circle.onTickerMouseButton(Qt.point(202, 151), true, Qt.LeftButton))
		verify(circle.onTickerMouseMove(Qt.point(212, 161)))
		compare(circle.center, Qt.point(210, 160))
		circle.onTickerMouseButton(Qt.point(212, 161), false, Qt.LeftButton)
		compare(getItem().m_circle.m_center.m_x, 210)
		compare(getItem().m_circle.m_center.m_y, 160)

		circle.isCenterVisible = false
		compare(circle.getTouchState(Qt.point(210, 160)), circle.touchNone)
		verify(!circle.onTickerMouseButton(Qt.point(210, 160), true, Qt.LeftButton))
	}

	function test_circleRadius(){
		let circle = createCircle()

		compare(circle.getTouchState(Qt.point(250, 150)), circle.touchDraggable)
		compare(circle.getTouchState(Qt.point(200, 103)), circle.touchDraggable)
		compare(circle.getTouchState(Qt.point(200, 105)), circle.touchNone)

		circle.isSelected = true
		compare(circle.getTouchState(Qt.point(250, 150)), circle.touchTicker)
		compare(circle.getTouchState(Qt.point(200, 100)), circle.touchTicker)
		// On the line between the tickers
		compare(circle.getTouchState(Qt.point(229, 109)), circle.touchDraggable)

		verify(circle.onTickerMouseButton(Qt.point(150, 150), true, Qt.LeftButton))
		compare(circle.circleEditMode, circle.circleEditRadius)
		verify(circle.onTickerMouseMove(Qt.point(200, 80)))
		compare(circle.radius, 70)
		compare(getItem().m_circle.m_radius, 50)
		circle.onTickerMouseButton(Qt.point(200, 80), false, Qt.LeftButton)
		compare(getItem().m_circle.m_radius, 70)

		circle.isEditableRadius = false
		compare(circle.getTouchState(Qt.point(270, 150)), circle.touchDraggable)
		verify(!circle.onTickerMouseButton(Qt.point(270, 150), true, Qt.LeftButton))
	}

	function test_circleNotEditablePosition(){
		let circle = createCircle()
		circle.isEditablePosition = false

		compare(circle.getTouchState(Qt.point(250, 150)), circle.touchInactive)
		compare(circle.getTouchState(Qt.point(200, 150)), circle.touchInactive)
		verify(!circle.isDraggable())
	}

	function test_annulusRadii(){
		let annulus = createAnnulus()

		compare(annulus.getTouchState(Qt.point(230, 150)), annulus.touchDraggable)
		compare(annulus.getTouchState(Qt.point(260, 150)), annulus.touchDraggable)
		compare(annulus.getTouchState(Qt.point(245, 150)), annulus.touchNone)

		// The inner tickers on the axes, the outer ones on the diagonals
		annulus.isSelected = true
		compare(annulus.getTouchState(Qt.point(230, 150)), annulus.touchTicker)
		compare(annulus.getTouchState(Qt.point(242, 192)), annulus.touchTicker)
		compare(annulus.getTouchState(Qt.point(260, 150)), annulus.touchDraggable)

		verify(annulus.onTickerMouseButton(Qt.point(242, 192), true, Qt.LeftButton))
		compare(annulus.annulusEditMode, annulus.annulusEditOuterRadius)
		annulus.onTickerMouseMove(Qt.point(280, 150))
		compare(annulus.outerRadius, 80)
		annulus.onTickerMouseButton(Qt.point(280, 150), false, Qt.LeftButton)
		compare(getItem().m_annulus.m_outerRadius, 80)

		verify(annulus.onTickerMouseButton(Qt.point(200, 120), true, Qt.LeftButton))
		compare(annulus.annulusEditMode, annulus.annulusEditInnerRadius)
		annulus.onTickerMouseMove(Qt.point(200, 110))
		compare(annulus.innerRadius, 40)
		annulus.onTickerMouseButton(Qt.point(200, 110), false, Qt.LeftButton)
		compare(getItem().m_annulus.m_innerRadius, 40)

		annulus.isEditableRadiusInner = false
		compare(annulus.getTouchState(Qt.point(240, 150)), annulus.touchDraggable)
		verify(!annulus.onTickerMouseButton(Qt.point(240, 150), true, Qt.LeftButton))
	}

	function test_segmentTouch(){
		let segment = createSegment()

		// The arcs only between the angles, the radial sides only between the radii
		compare(segment.getTouchState(Qt.point(221, 171)), segment.touchDraggable)
		compare(segment.getTouchState(Qt.point(170, 150)), segment.touchNone)
		compare(segment.getTouchState(Qt.point(245, 150)), segment.touchDraggable)
		compare(segment.getTouchState(Qt.point(270, 150)), segment.touchNone)
		compare(segment.getTouchState(Qt.point(200, 195)), segment.touchDraggable)
		compare(segment.getTouchState(Qt.point(225, 175)), segment.touchNone)

		segment.isSelected = true
		// The radius tickers in the middle direction, the angle tickers on the middle radius
		compare(segment.getTouchState(Qt.point(221, 171)), segment.touchTicker)
		compare(segment.getTouchState(Qt.point(242, 192)), segment.touchTicker)
		compare(segment.getTouchState(Qt.point(245, 150)), segment.touchTicker)
		compare(segment.getTouchState(Qt.point(200, 195)), segment.touchTicker)
	}

	function test_segmentAngles(){
		let segment = createSegment()
		segment.isSelected = true

		verify(segment.onTickerMouseButton(Qt.point(245, 150), true, Qt.LeftButton))
		compare(segment.annulusEditMode, segment.annulusEditAngle1)
		segment.onTickerMouseMove(Qt.point(200, 105))
		fuzzyCompare(segment.beginAngle, -Math.PI / 2, 1e-9)
		fuzzyCompare(segment.endAngle, Math.PI / 2, 1e-9)
		segment.onTickerMouseButton(Qt.point(200, 105), false, Qt.LeftButton)
		fuzzyCompare(getItem().m_annulusSegment.m_beginAngle, -Math.PI / 2, 1e-9)

		verify(segment.onTickerMouseButton(Qt.point(200, 195), true, Qt.LeftButton))
		compare(segment.annulusEditMode, segment.annulusEditAngle2)
		// Past PI the angle of the mouse jumps to -PI: the begin angle goes one turn down, so the segment keeps growing
		segment.onTickerMouseMove(Qt.point(160, 170))
		segment.onTickerMouseMove(Qt.point(155, 151))
		fuzzyCompare(segment.endAngle, Math.atan2(1, -45), 1e-9)
		segment.onTickerMouseMove(Qt.point(155, 149))
		fuzzyCompare(segment.endAngle, Math.atan2(-1, -45), 1e-9)
		fuzzyCompare(segment.beginAngle, -Math.PI / 2 - 2 * Math.PI, 1e-9)
		verify(segment.endAngle - segment.beginAngle > Math.PI)
		segment.onTickerMouseButton(Qt.point(155, 149), false, Qt.LeftButton)
	}

	function test_segmentRadius(){
		let segment = createSegment()
		segment.isSelected = true

		verify(segment.onTickerMouseButton(Qt.point(242, 192), true, Qt.LeftButton))
		compare(segment.annulusEditMode, segment.annulusEditOuterRadius)
		segment.onTickerMouseMove(Qt.point(200, 220))
		compare(segment.outerRadius, 70)
		segment.onTickerMouseButton(Qt.point(200, 220), false, Qt.LeftButton)
		compare(getItem().m_annulusSegment.m_outerRadius, 70)
	}

	function test_pointIsPin(){
		let point = createShape('{"__typename":"Point2dShape","point":{"x":100,"y":80}}')

		verify(point.hasTickers)
		compare(point.getTouchState(Qt.point(104, 84)), point.touchTicker)
		compare(point.getTouchState(Qt.point(110, 80)), point.touchNone)

		point.isSelected = true
		verify(point.onTickerMouseButton(Qt.point(101, 81), true, Qt.LeftButton))
		verify(point.onTickerMouseMove(Qt.point(131, 61)))
		point.onTickerMouseButton(Qt.point(131, 61), false, Qt.LeftButton)
		compare(getItem().m_point.m_x, 130)
		compare(getItem().m_point.m_y, 60)

		point.isEditablePosition = false
		compare(point.getTouchState(Qt.point(130, 60)), point.touchInactive)
		verify(!point.onTickerMouseButton(Qt.point(130, 60), true, Qt.LeftButton))
	}

	function test_mouseDragsCircleOnLine(){
		let circle = createCircle()

		mousePress(graphicsView, 200, 100)
		verify(circle.isSelected)
		verify(graphicsView.isShapeDragActive)
		mouseMove(graphicsView, 210, 105, -1, Qt.LeftButton)
		mouseMove(graphicsView, 220, 110, -1, Qt.LeftButton)
		mouseRelease(graphicsView, 220, 110)

		compare(getItem().m_circle.m_center.m_x, 220)
		compare(getItem().m_circle.m_center.m_y, 160)
	}

	function test_mouseSelectsAtPin(){
		let circle = createCircle()

		// A ticker of an unselected shape only selects it
		mousePress(graphicsView, 200, 150)
		verify(circle.isSelected)
		mouseMove(graphicsView, 210, 160, -1, Qt.LeftButton)
		mouseRelease(graphicsView, 210, 160)
		compare(circle.center, Qt.point(200, 150))

		mousePress(graphicsView, 200, 150)
		compare(graphicsView.tickerFocusedShape, circle)
		mouseMove(graphicsView, 205, 155, -1, Qt.LeftButton)
		mouseMove(graphicsView, 210, 160, -1, Qt.LeftButton)
		mouseRelease(graphicsView, 210, 160)
		compare(getItem().m_circle.m_center.m_x, 210)
	}

	function test_mouseChangesSegmentRadius(){
		let segment = createSegment()
		segment.isSelected = true

		mousePress(graphicsView, 221, 171)
		mouseMove(graphicsView, 215, 165, -1, Qt.LeftButton)
		mouseMove(graphicsView, 210, 160, -1, Qt.LeftButton)
		mouseRelease(graphicsView, 210, 160)

		fuzzyCompare(getItem().m_annulusSegment.m_innerRadius, Math.sqrt(200), 1e-9)
		compare(getItem().m_annulusSegment.m_outerRadius, 60)
	}
}
