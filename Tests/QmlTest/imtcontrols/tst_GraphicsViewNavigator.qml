import QtQuick 2.12
import QtTest 1.12
import imtcontrols 1.0

// The draw buffer (iview::CDrawBuffer) and the navigator (iview::CPopupNavigator) of GraphicsView
TestCase {
	id: testCase

	name: "GraphicsViewNavigator"

	width: 400
	height: 300

	GraphicsView {
		id: graphicsView

		width: 400
		height: 300
	}

	// An image of 1000 x 500 view units with an overview image
	QtObject {
		id: testImageShape

		property string overview: ""

		function getImageRect(){
			return Qt.rect(0, 0, 1000, 500)
		}

		function getOverviewImage(){
			return overview
		}
	}

	function init(){
		graphicsView.isDrawBufferEnabled = true
		graphicsView.navigatorShape = null
		graphicsView.isNavigatorVisible = false
		graphicsView.deltaX = 0
		graphicsView.deltaY = 0
		testImageShape.overview = ""
	}

	function test_bufferedLayers(){
		// The background buffer of iview::CCalibratedViewBase: background and calibration
		verify(graphicsView.isLayerBuffered(graphicsView.getBackgroundLayer()))
		verify(graphicsView.isLayerBuffered(graphicsView.getCalibrationLayer()))
		verify(!graphicsView.isLayerBuffered(graphicsView.getInactiveLayer()))
		verify(!graphicsView.isLayerBuffered(graphicsView.getActiveLayer()))
		verify(!graphicsView.isLayerBuffered(graphicsView.getToolsLayer()))

		graphicsView.isDrawBufferEnabled = false
		verify(!graphicsView.isLayerBuffered(graphicsView.getBackgroundLayer()))
	}

	function test_bufferInvalidation(){
		let revision = graphicsView.bufferRevision

		// A change in the active layer leaves the buffer
		graphicsView.requestLayerPaint(graphicsView.getActiveLayer())
		compare(graphicsView.bufferRevision, revision)

		graphicsView.requestLayerPaint(graphicsView.getBackgroundLayer())
		compare(graphicsView.bufferRevision, revision + 1)

		graphicsView.requestPaint()
		compare(graphicsView.bufferRevision, revision + 2)
	}

	function test_bufferRepaintedOnViewChange(){
		// The key is the one of the moment of the paint
		graphicsView.updateDrawBuffer()
		tryVerify(function(){ return graphicsView.drawBufferCanvas.paintedKey !== "" })
		let key = graphicsView.drawBufferCanvas.paintedKey

		// Nothing changed
		graphicsView.updateDrawBuffer()
		compare(graphicsView.drawBufferCanvas.paintedKey, key)

		// Moved view
		graphicsView.deltaX = 25
		graphicsView.updateDrawBuffer()
		tryVerify(function(){ return graphicsView.drawBufferCanvas.paintedKey !== key })
		key = graphicsView.drawBufferCanvas.paintedKey

		// Changed content of a buffered layer
		graphicsView.invalidateDrawBuffer()
		graphicsView.updateDrawBuffer()
		tryVerify(function(){ return graphicsView.drawBufferCanvas.paintedKey !== key })

		graphicsView.isDrawBufferEnabled = false
		graphicsView.updateDrawBuffer()
		compare(graphicsView.drawBufferCanvas.paintedKey, "")
	}

	function test_visibleViewRect(){
		let rect = graphicsView.getVisibleViewRect()
		compare(rect.x, 0)
		compare(rect.y, 0)
		compare(rect.width, 400)
		compare(rect.height, 300)

		graphicsView.centerOn(Qt.point(500, 250))
		compare(graphicsView.deltaX, -300)
		compare(graphicsView.deltaY, -100)

		rect = graphicsView.getVisibleViewRect()
		compare(rect.x, 300)
		compare(rect.y, 100)
	}

	function test_navigator(){
		let navigator = graphicsView.navigator
		navigator.maxSize = 200
		graphicsView.navigatorShape = testImageShape
		graphicsView.isNavigatorVisible = true
		navigator.refresh()

		// 0.2 navigator pixels per view unit
		fuzzyCompare(navigator.navigatorScale, 0.2, 1e-9)
		fuzzyCompare(navigator.width, 200, 1e-9)
		fuzzyCompare(navigator.height, 100, 1e-9)
		fuzzyCompare(navigator.sliderRect.width, 80, 1e-9)
		fuzzyCompare(navigator.sliderRect.height, 60, 1e-9)
		compare(navigator.source, "")

		// A click centers the view there
		navigator.moveTo(Qt.point(100, 50))
		compare(graphicsView.deltaX, -300)
		compare(graphicsView.deltaY, -100)
		fuzzyCompare(navigator.sliderRect.x, 60, 1e-9)
		fuzzyCompare(navigator.sliderRect.y, 20, 1e-9)

		// The overview image of the shape
		testImageShape.overview = "image://tiles/img/2/0/0"
		navigator.refresh()
		compare(navigator.source, "image://tiles/img/2/0/0")
	}
}
