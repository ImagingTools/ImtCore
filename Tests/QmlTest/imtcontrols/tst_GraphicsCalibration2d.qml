import QtQuick 2.12
import QtTest 1.12
import imtcontrols 1.0
import imt2dPaintSystemSdl 1.0

// GraphicsCalibration2d against the values of AcfSln icalib (the same reference values as
// Include/imt2d/Test/CCalibrationConvertersTest.cpp, which checks them with the icalib classes)
TestCase {
	id: testCase

	name: "GraphicsCalibration2d"

	GraphicsCalibration2d {
		id: calibration
	}

	readonly property var affineModel: ({"type": "affine", "transform": [2.0, 0.5, -0.25, 1.5, 10.0, -5.0]})
	readonly property var perspectiveModel: ({"type": "perspective", "transform": [1.2, 0.1, -0.05, 0.9, 100.0, 50.0], "axis": Qt.point(0.001, -0.0005)})
	readonly property var lensModel: ({"type": "lens", "center": Qt.point(320.0, 240.0), "distortion": 0.0004, "scale": 2.0})

	readonly property var logPositions: [Qt.point(0, 0), Qt.point(10, 5), Qt.point(-20, 30), Qt.point(55.5, -12.25)]
	readonly property var viewPositions: [Qt.point(400, 300), Qt.point(123.5, -45)]

	// A view of 400 x 300 pixels for the grid
	Item {
		id: testViewItem

		width: 400
		height: 300

		property CanvasMatrix viewMatrix: CanvasMatrix{}
		property var displayCalibration: null
		property real minGridDistance: 10
		property bool isCalibrationGridVisible: true
	}

	GraphicsLayer {
		id: testLayer
	}

	CalibrationGridShape {
		id: gridShape

		viewItem: testViewItem
		layer: testLayer
	}

	// Records the lines of the grid
	QtObject {
		id: testContext

		property real lineWidth: 1
		property real globalAlpha: 1
		property string strokeStyle: ""
		property int strokeCount: 0
		property int lineCount: 0

		function save(){}
		function restore(){}
		function beginPath(){}
		function moveTo(x, y){}
		function lineTo(x, y){
			lineCount++
		}
		function stroke(){
			strokeCount++
		}
	}

	GraphicsShapeFactoryManager {
		id: factoryManager
	}

	GraphicsModel {
		id: graphicsModel
	}

	function init(){
		calibration.chain = []
		calibration.argumentArea = null
		calibration.resultArea = null
		testViewItem.viewMatrix.matrix = [[1, 0, 0], [0, 1, 0], [0, 0, 1]]
		testViewItem.displayCalibration = null
		testContext.lineCount = 0
		testContext.strokeCount = 0
	}

	function verifyPoint(actual, expectedX, expectedY){
		verify(actual !== null, "position not defined")
		let tolerance = 1e-9
		verify(Math.abs(actual.x - expectedX) <= tolerance * Math.max(1, Math.abs(expectedX)), "x " + actual.x + " != " + expectedX)
		verify(Math.abs(actual.y - expectedY) <= tolerance * Math.max(1, Math.abs(expectedY)), "y " + actual.y + " != " + expectedY)
	}

	function verifyReference(positions, invPositions, distance){
		for(let i = 0; i < positions.length; i++){
			verifyPoint(calibration.getPositionAt(logPositions[i]), positions[i][0], positions[i][1])
		}

		for(let i = 0; i < invPositions.length; i++){
			verifyPoint(calibration.getInvPositionAt(viewPositions[i]), invPositions[i][0], invPositions[i][1])
		}

		verify(Math.abs(calibration.getDistance(logPositions[1], logPositions[2]) - distance) <= 1e-9 * distance)
	}

	function test_identity(){
		verify(calibration.isIdentity())
		verifyPoint(calibration.getPositionAt(Qt.point(3, 4)), 3, 4)
		verifyPoint(calibration.getInvPositionAt(Qt.point(3, 4)), 3, 4)
	}

	function test_affine(){
		calibration.chain = [affineModel]
		verifyReference(
					[[10.0, -5.0], [28.75, 7.5], [-37.5, 30.0], [124.0625, 4.375]],
					[[211.6, 132.8], [51.28, -43.76]],
					69.96650984578265)
	}

	function test_perspective(){
		calibration.chain = [perspectiveModel]
		verifyReference(
					[[100.0, 50.0], [110.91811414392059, 55.086848635235725], [77.20207253886011, 77.72020725388602], [157.50618156128573, 41.940421523607675]],
					[[318.9655172413793, 298.8505747126436], [23.053265105920406, -112.07147970411219]],
					40.60837824728539)
	}

	function test_lens(){
		calibration.chain = [lensModel]
		verifyReference(
					[[320.0, 240.0], [340.0894427191, 250.04472135955], [279.42311179592576, 300.8653323061113], [433.52351121455797, 214.94300878597593]],
					[[39.23048454132649, 29.422863405994867], [-92.25275192032232, -133.80170125848275]],
					79.13999118436796)
	}

	// Lens correction, then the affine calibration
	function test_chain(){
		calibration.chain = [lensModel, affineModel]
		verifyReference(
					[[590.0, 515.0], [627.6677050983126, 540.111803398875], [493.6298905153237, 586.0095543571299], [823.311270232622, 534.1762687862429]],
					[[-52.64109034446032, -52.05834764692016], [-125.23608204161522, -132.2454251270048]],
					141.67829502506615)
	}

	function test_perspectiveLocalTransform(){
		calibration.chain = [perspectiveModel]
		let local = calibration.getLocalTransform(Qt.point(10, 5))
		let divider = 0.001 * 10 - 0.0005 * 5 + 1
		compare(local.length, 6)
		verify(Math.abs(local[0] - 1.2 / divider) < 1e-12)
		verify(Math.abs(local[3] - 0.9 / divider) < 1e-12)
		verify(Math.abs(local[4] - 100 / divider) < 1e-12)
	}

	// Pixel -> logical (0.5 x + 1, 0.25 y - 2) on a grid of every 3rd pixel
	function createLutModel(){
		let values = []
		for(let row = 0; row < 3; row++){
			for(let column = 0; column < 4; column++){
				values.push(0.5 * column * 3 + 1, 0.25 * row * 3 - 2)
			}
		}

		return {"type": "lut", "step": 3, "columns": 4, "rows": 3, "values": values}
	}

	function test_lut(){
		calibration.chain = [createLutModel()]

		verifyPoint(calibration.getInvPositionAt(Qt.point(4.5, 1.5)), 3.25, -1.625)
		verifyPoint(calibration.getPositionAt(Qt.point(3.25, -1.625)), 4.5, 1.5)
		verifyPoint(calibration.getPositionAt(Qt.point(1, -2)), 0, 0)
		verifyPoint(calibration.getPositionAt(Qt.point(5.5, -0.5)), 9, 6)

		// Outside the grid
		compare(calibration.getInvPositionAt(Qt.point(9.5, 0)), null)
		compare(calibration.getPositionAt(Qt.point(100, 0)), null)

		// As icalib::CLUTCalibration2d: no distance, no local transform
		compare(calibration.getDistance(Qt.point(1, -2), Qt.point(2, -2)), -1)
		compare(calibration.getLocalTransform(Qt.point(1, -2)), null)
	}

	function test_lutUndefinedNode(){
		let model = createLutModel()
		model.values[(1 * 4 + 1) * 2] = NaN
		calibration.chain = [model]

		// The cells around node (1, 1) are not defined
		compare(calibration.getInvPositionAt(Qt.point(4.5, 1.5)), null)
		verifyPoint(calibration.getInvPositionAt(Qt.point(7.5, 4.5)), 4.75, -0.875)
	}

	function test_setFromSdl(){
		verify(graphicsModel.createFromJson('{"shapes":[],"displayCalibrationId":"c2","calibrations":['
					+ '{"id":"c1","chain":[{"__typename":"PerspectiveCalibration2d",'
					+ '"affinePart":{"m11":1.2,"m12":0.1,"m13":0,"m21":-0.05,"m22":0.9,"m23":0,"m31":100,"m32":50,"m33":1},'
					+ '"perspectiveAxis":{"x":0.001,"y":-0.0005}}],'
					+ '"argumentArea":{"topLeft":{"x":-10,"y":-20},"bottomRight":{"x":90,"y":180}},'
					+ '"argumentUnit":{"unitName":"mm","displayMultiplicationFactor":1}},'
					+ '{"id":"c2","chain":[{"__typename":"SimpleLensCorrection","opticalCenter":{"x":320,"y":240},'
					+ '"distortionFactor":0.0004,"scaleFactor":2},'
					+ '{"__typename":"AffineCalibration2d","transform":{"m11":2,"m12":0.5,"m13":0,"m21":-0.25,"m22":1.5,"m23":0,"m31":10,"m32":-5,"m33":1}}]},'
					+ '{"id":"c3","chain":[{"__typename":"LutCalibrationGrid","imageSize":{"x":10,"y":7},"step":3,"columns":2,"rows":2,'
					+ '"values":[1,-2,2.5,-2,1,-1.25,2.5,-1.25]}]}]}'))

		compare(graphicsModel.m_calibrations.count, 3)

		calibration.setFromSdl(graphicsModel.m_calibrations.get(0).item)
		compare(calibration.calibrationId, "c1")
		compare(calibration.chain.length, 1)
		compare(calibration.chain[0].type, "perspective")
		verifyPoint(calibration.getPositionAt(Qt.point(10, 5)), 110.91811414392059, 55.086848635235725)
		compare(calibration.argumentArea.x, -10)
		compare(calibration.argumentArea.height, 200)
		compare(calibration.resultArea, null)
		compare(calibration.argumentUnitName, "mm")

		calibration.setFromSdl(graphicsModel.m_calibrations.get(1).item)
		compare(calibration.chain.length, 2)
		verifyPoint(calibration.getPositionAt(Qt.point(10, 5)), 627.6677050983126, 540.111803398875)
		compare(calibration.argumentArea, null)

		calibration.setFromSdl(graphicsModel.m_calibrations.get(2).item)
		compare(calibration.chain[0].type, "lut")
		compare(calibration.chain[0].values.length, 8)
		verifyPoint(calibration.getInvPositionAt(Qt.point(1.5, 1.5)), 1.75, -1.625)
	}

	// A view with 1 pixel per view unit and a calibration of 2 pixels per mm: the grid lines are 10 pixels apart at least,
	// so 5 mm (10 pixels), every 2nd and 20th line stronger
	function test_gridDistance(){
		calibration.chain = [{"type": "affine", "transform": [2, 0, 0, 2, 0, 0]}]

		let gridInfo = gridShape.calculateGrid(calibration, 400, 300)
		verify(gridInfo !== null)
		compare(gridInfo.grid, 5)
		compare(gridInfo.levels, [2, 20])
		compare(gridInfo.firstIndexX, 0)
		compare(gridInfo.lastIndexX, 40)
		compare(gridInfo.firstIndexY, 0)
		compare(gridInfo.lastIndexY, 30)

		// The distance needed is minGridDistance / (view scale * calibration scale); the grid is 10^ceil(log10(distance)),
		// or half of it if that is still large enough

		// 10 / (0.25 * 2) = 20: 100, half of it 50
		testViewItem.viewMatrix.matrix = [[0.25, 0, 0], [0, 0.25, 0], [0, 0, 1]]
		gridInfo = gridShape.calculateGrid(calibration, 400, 300)
		compare(gridInfo.grid, 50)
		compare(gridInfo.levels, [2, 20])

		// 10 / (0.3 * 2) = 16.7: 100, half of it 50
		testViewItem.viewMatrix.matrix = [[0.3, 0, 0], [0, 0.3, 0], [0, 0, 1]]
		gridInfo = gridShape.calculateGrid(calibration, 400, 300)
		compare(gridInfo.grid, 50)

		// 10 / (2 * 2) = 2.5: 10, half of it 5
		testViewItem.viewMatrix.matrix = [[2, 0, 0], [0, 2, 0], [0, 0, 1]]
		gridInfo = gridShape.calculateGrid(calibration, 400, 300)
		compare(gridInfo.grid, 5)

		// 10 / (1.2 * 2) = 4.17: 10, half of it 5
		testViewItem.viewMatrix.matrix = [[1.2, 0, 0], [0, 1.2, 0], [0, 0, 1]]
		gridInfo = gridShape.calculateGrid(calibration, 400, 300)
		compare(gridInfo.grid, 5)

		// 10 / (0.8 * 2) = 6.25: 10, half of it is too small; every 5th and 10th line stronger
		testViewItem.viewMatrix.matrix = [[0.8, 0, 0], [0, 0.8, 0], [0, 0, 1]]
		gridInfo = gridShape.calculateGrid(calibration, 400, 300)
		compare(gridInfo.grid, 10)
		compare(gridInfo.levels, [5, 10])
	}

	function test_gridLimitedToArgumentArea(){
		calibration.chain = [{"type": "affine", "transform": [2, 0, 0, 2, 0, 0]}]
		calibration.argumentArea = Qt.rect(10, 10, 20, 30)

		let gridInfo = gridShape.calculateGrid(calibration, 400, 300)
		compare(gridInfo.firstIndexX, 2)
		compare(gridInfo.lastIndexX, 6)
		compare(gridInfo.firstIndexY, 2)
		compare(gridInfo.lastIndexY, 8)

		calibration.argumentArea = null
	}

	function test_gridDraw(){
		calibration.chain = [{"type": "affine", "transform": [2, 0, 0, 2, 0, 0]}]
		testViewItem.displayCalibration = calibration

		gridShape.draw(testContext, gridShape.identityMatrix)

		// 41 x 31 nodes: 40 * 31 horizontal and 41 * 30 vertical lines, one path for each of the three levels
		compare(testContext.lineCount, 40 * 31 + 41 * 30)
		compare(testContext.strokeCount, 3)

		testViewItem.isCalibrationGridVisible = false
		testContext.lineCount = 0
		gridShape.draw(testContext, gridShape.identityMatrix)
		compare(testContext.lineCount, 0)
		testViewItem.isCalibrationGridVisible = true
	}

	function test_gridOfNonlinearCalibration(){
		calibration.chain = [lensModel]
		testViewItem.displayCalibration = calibration

		let gridInfo = gridShape.calculateGrid(calibration, 400, 300)
		verify(gridInfo !== null)
		verify(gridInfo.grid > 0)

		gridShape.draw(testContext, gridShape.identityMatrix)
		verify(testContext.lineCount > 0)
	}

	function test_factoryAssignsCalibrations(){
		verify(graphicsModel.createFromJson('{"displayCalibrationId":"mm","calibrations":['
					+ '{"id":"mm","chain":[{"__typename":"AffineCalibration2d","transform":{"m11":2,"m12":0,"m13":0,"m21":0,"m22":2,"m23":0,"m31":0,"m32":0,"m33":1}}]}],'
					+ '"shapes":['
					+ '{"__typename":"Point2dShape","point":{"x":10,"y":20},"attributes":{"calibrationId":"mm"}},'
					+ '{"__typename":"Point2dShape","point":{"x":10,"y":20}},'
					+ '{"__typename":"ShapeGroup","attributes":{"calibrationId":"mm"},"shapes":['
					+ '{"__typename":"Point2dShape","point":{"x":1,"y":2}}]}]}'))

		factoryManager.setGraphicsModel(graphicsModel)
		compare(factoryManager.calibrations.length, 1)
		let mmCalibration = factoryManager.getCalibration("mm")
		verify(mmCalibration !== null)
		compare(factoryManager.getCalibration("other"), null)

		let firstIndex = testLayer.shapeModel.length
		for(let i = 0; i < graphicsModel.m_shapes.count; i++){
			verify(factoryManager.createShape(graphicsModel.m_shapes.get(i).item, testLayer))
		}

		let calibratedShape = testLayer.shapeModel[firstIndex]
		compare(calibratedShape.calibrationId, "mm")
		compare(calibratedShape.calibration, mmCalibration)
		verify(calibratedShape.hasCalibration)
		calibratedShape.viewItem = testViewItem
		verifyPoint(calibratedShape.getScreenPosition(Qt.point(10, 20)), 20, 40)
		verifyPoint(calibratedShape.getLogPosition(Qt.point(20, 40)), 10, 20)

		let plainShape = testLayer.shapeModel[firstIndex + 1]
		compare(plainShape.calibration, null)
		verify(!plainShape.hasCalibration)

		// The shape of the group gets the calibration of the group
		compare(testLayer.shapeModel[firstIndex + 2].calibrationId, "mm")

		factoryManager.releaseShapes(testLayer)
		factoryManager.setGraphicsModel(null)
		compare(factoryManager.calibrations.length, 0)
	}
}
