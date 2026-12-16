import QtQuick 2.12
import QtTest 1.12
import imtcontrols 1.0

// Rulers (iview::IRuler, IViewRulersAccessor) and the coordinate display of GraphicsView
TestCase {
	id: testCase

	name: "GraphicsViewRuler"

	width: 400
	height: 300

	GraphicsViewRuler {
		id: ruler

		width: 200
		height: 20
	}

	GraphicsView {
		id: graphicsView

		width: 400
		height: 300
		rulerThickness: 20
	}

	GraphicsCalibration2d {
		id: calibration
	}

	// Records nothing: the grid lines are tested in tst_GraphicsCalibration2d
	QtObject {
		id: testContext

		property real lineWidth: 1
		property real globalAlpha: 1
		property string strokeStyle: ""

		function save(){}
		function restore(){}
		function beginPath(){}
		function moveTo(x, y){}
		function lineTo(x, y){}
		function stroke(){}
	}

	function init(){
		ruler.reset()
		ruler.displayFactor = 1
		calibration.chain = []
		calibration.argumentUnitName = ""
		calibration.argumentUnitFactor = 1
		graphicsView.displayCalibration = null
		graphicsView.isRulerVisible = false
		graphicsView.updateCursorPosition(null)
	}

	function drawRulers(){
		verify(graphicsView.calibrationGridShape !== null)
		graphicsView.calibrationGridShape.draw(testContext, graphicsView.calibrationGridShape.identityMatrix)
	}

	function findMark(rulerItem, levelIndex, value){
		for(let i = 0; i < rulerItem.getMarksCount(levelIndex); i++){
			let mark = rulerItem.getMark(i, levelIndex)
			if(Math.abs(mark[1] - value) < 1e-9){
				return mark
			}
		}

		return null
	}

	function test_rulerModel(){
		compare(ruler.getLevelsCount(), 0)
		compare(ruler.getMarksCount(0), 0)

		ruler.setLevelsCount(3)
		compare(ruler.getLevelsCount(), 3)

		ruler.insertMark(0, [0.25, 10])
		ruler.insertMark(2, [0.5, 12])
		ruler.insertMark(2, [0.75, 14])
		ruler.insertMark(5, [0.1, 1]) // no such level
		compare(ruler.getMarksCount(0), 1)
		compare(ruler.getMarksCount(1), 0)
		compare(ruler.getMarksCount(2), 2)
		compare(ruler.getMark(1, 2), [0.75, 14])

		// Clear keeps the levels
		ruler.clear()
		compare(ruler.getLevelsCount(), 3)
		compare(ruler.getMarksCount(2), 0)

		ruler.reset()
		compare(ruler.getLevelsCount(), 0)

		let line = ruler.getScreenLine()
		compare(line.point2.x, 200)
		compare(line.point2.y, 0)
	}

	function test_rulerValueText(){
		ruler.setLevelsCount(3)
		ruler.insertMark(0, [0.1, 0])
		ruler.insertMark(0, [0.5, 100])
		compare(ruler.getValueText(100), "100")

		ruler.clear()
		ruler.insertMark(0, [0.1, 0.5])
		ruler.insertMark(0, [0.5, 0.55])
		compare(ruler.getValueText(0.5), "0.50")

		// The display factor of the unit (e.g. mm shown as cm)
		ruler.displayFactor = 0.1
		compare(ruler.getValueText(0.5), "0.050")
		compare(ruler.getValueText(-0.0001), "0.000")
	}

	function test_viewportWithRulers(){
		compare(graphicsView.viewportWidth, 400)
		compare(graphicsView.viewportHeight, 300)
		compare(graphicsView.getTopRuler(), null)
		compare(graphicsView.calibrationGridShape, null)

		graphicsView.isRulerVisible = true
		compare(graphicsView.viewportWidth, 380)
		compare(graphicsView.viewportHeight, 280)
		verify(graphicsView.getTopRuler() !== null)
		verify(graphicsView.getLeftRuler() !== null)

		// Without a display calibration the grid shape only fills the rulers
		verify(graphicsView.calibrationGridShape !== null)

		graphicsView.isRulerVisible = false
		compare(graphicsView.calibrationGridShape, null)
		compare(graphicsView.viewportWidth, 400)
	}

	function test_rulerMarksInPixels(){
		graphicsView.isRulerVisible = true
		drawRulers()

		let topRuler = graphicsView.getTopRuler()
		let leftRuler = graphicsView.getLeftRuler()
		compare(topRuler.getLevelsCount(), 3)

		// 10 pixels between the lines: level 0 every 100, level 1 every 50, level 2 the others
		let mark = findMark(topRuler, 0, 100)
		verify(mark !== null)
		fuzzyCompare(mark[0], 100 / 380, 1e-9)
		verify(findMark(topRuler, 1, 50) !== null)
		verify(findMark(topRuler, 2, 10) !== null)
		compare(findMark(topRuler, 0, 10), null)

		mark = findMark(leftRuler, 0, 200)
		verify(mark !== null)
		fuzzyCompare(mark[0], 200 / 280, 1e-9)

		compare(graphicsView.getUnitName(), "px")
	}

	function test_rulerMarksWithCalibration(){
		// 2 view pixels per millimeter
		calibration.chain = [{"type": "affine", "transform": [2, 0, 0, 2, 0, 0]}]
		calibration.argumentUnitName = "mm"
		graphicsView.displayCalibration = calibration
		graphicsView.isRulerVisible = true
		drawRulers()

		let topRuler = graphicsView.getTopRuler()

		// Lines at least 10 pixels = 5 mm apart: 5 mm, level 0 every 100 mm, level 1 every 10 mm
		let mark = findMark(topRuler, 0, 100)
		verify(mark !== null)
		fuzzyCompare(mark[0], 200 / 380, 1e-9)
		verify(findMark(topRuler, 1, 10) !== null)
		verify(findMark(topRuler, 2, 5) !== null)
		compare(graphicsView.getUnitName(), "mm")

		graphicsView.displayCalibration = null
		verify(graphicsView.calibrationGridShape !== null) // still for the rulers
	}

	function test_rulersOfRotatedCalibration(){
		// Rotated by 90 degrees: the top edge shows the logical y coordinate
		calibration.chain = [{"type": "affine", "transform": [0, 1, -1, 0, 380, 0]}]
		graphicsView.displayCalibration = calibration
		graphicsView.isRulerVisible = true
		drawRulers()

		// Screen x = 380 - logical y
		let mark = findMark(graphicsView.getTopRuler(), 0, 100)
		verify(mark !== null)
		fuzzyCompare(mark[0], 280 / 380, 1e-9)

		// Screen y = logical x
		mark = findMark(graphicsView.getLeftRuler(), 0, 100)
		verify(mark !== null)
		fuzzyCompare(mark[0], 100 / 280, 1e-9)
	}

	function test_cursorPosition(){
		compare(graphicsView.cursorLogPosition, null)
		compare(graphicsView.cursorPositionText, "")

		calibration.chain = [{"type": "affine", "transform": [2, 0, 0, 2, 0, 0]}]
		calibration.argumentUnitName = "mm"
		graphicsView.displayCalibration = calibration
		graphicsView.isRulerVisible = true

		graphicsView.updateCursorPosition(Qt.point(100, 50))
		fuzzyCompare(graphicsView.cursorLogPosition.x, 50, 1e-9)
		fuzzyCompare(graphicsView.cursorLogPosition.y, 25, 1e-9)

		// One screen pixel is 0.5 mm: one decimal
		compare(graphicsView.cursorPositionText, "x: 50.0 mm, y: 25.0 mm")
		fuzzyCompare(graphicsView.getTopRuler().cursorPosition, 100 / 380, 1e-9)
		fuzzyCompare(graphicsView.getLeftRuler().cursorPosition, 50 / 280, 1e-9)

		graphicsView.updateCursorPosition(null)
		compare(graphicsView.cursorLogPosition, null)
		compare(graphicsView.cursorPositionText, "")
		compare(graphicsView.getTopRuler().cursorPosition, -1)

		// Without calibration in pixels
		graphicsView.displayCalibration = null
		graphicsView.updateCursorPosition(Qt.point(10, 20))
		compare(graphicsView.cursorPositionText, "x: 10 px, y: 20 px")
	}
}
