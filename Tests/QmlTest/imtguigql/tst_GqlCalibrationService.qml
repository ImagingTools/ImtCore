import QtQuick 2.12
import QtTest 1.12
import imtcontrols 1.0
import imtguigql 1.0
import imtqmltest 1.0

TestCase {
	id: testCase

	name: "GqlCalibrationService"

	GqlCalibrationService {
		id: calibrationService
	}

	GraphicsCalibration2d {
		id: calibration
	}

	property var lastResult: undefined
	property int resultCount: 0

	function storeResult(result){
		lastResult = result
		resultCount++
	}

	function init(){
		GqlTestTransport.reset()
		lastResult = undefined
		resultCount = 0
		calibration.chain = []
		calibration.argumentUnitName = ""
	}

	function test_measureDistances(){
		GqlTestTransport.queueResponse("MeasureDistances", '{"data":{"MeasureDistances":{"calibrationId":"cam","direction":"VIEW_TO_LOGICAL",'
					+ '"distances":[{"isMeasured":true,"distance":12.5},{"isMeasured":false}],"unit":{"unitName":"mm","displayMultiplicationFactor":0.1}}}}')

		calibrationService.measureDistances("cam", calibrationService.viewToLogical,
					[[Qt.point(10, 20), Qt.point(30, 40)], [Qt.point(-1, -2), Qt.point(5000, 6000)]], storeResult)

		tryCompare(testCase, "resultCount", 1)
		verify(lastResult !== null)
		compare(lastResult.distances.length, 2)
		compare(lastResult.distances[0], 12.5)
		compare(lastResult.distances[1], null) // not defined
		compare(lastResult.unitName, "mm")
		compare(lastResult.unitFactor, 0.1)
		compare(calibrationService.runningRequests, 0)

		let request = GqlTestTransport.parseRequest(GqlTestTransport.requests()[0].body)
		verify(request.parsed)
		compare(request.commandId, "MeasureDistances")
		compare(request.params.input.calibrationId, "cam")
		compare(request.params.input.direction, "VIEW_TO_LOGICAL")
		compare(request.params.input.lines.length, 2)
		compare(request.params.input.lines[0].point1.x, 10)
		compare(request.params.input.lines[1].point2.y, 6000)
	}

	function test_transformPositions(){
		GqlTestTransport.queueResponse("TransformPositions", '{"data":{"TransformPositions":{"calibrationId":"cam","direction":"LOGICAL_TO_VIEW",'
					+ '"positions":[{"position":{"x":1.5,"y":-2}},{}]}}}')

		calibrationService.transformPositions("cam", calibrationService.logicalToView, [Qt.point(3, 4), Qt.point(1e9, 0)], storeResult)

		tryCompare(testCase, "resultCount", 1)
		compare(lastResult.positions.length, 2)
		compare(lastResult.positions[0].x, 1.5)
		compare(lastResult.positions[0].y, -2)
		compare(lastResult.positions[1], null)
		compare(lastResult.unitName, "") // no unit
		compare(lastResult.unitFactor, 1)

		let request = GqlTestTransport.parseRequest(GqlTestTransport.requests()[0].body)
		compare(request.commandId, "TransformPositions")
		compare(request.params.input.direction, "LOGICAL_TO_VIEW")
		compare(request.params.input.positions.length, 2)
		compare(request.params.input.positions[0].y, 4)
	}

	function test_loadCalibration(){
		GqlTestTransport.queueResponse("GetCalibration", '{"data":{"GetCalibration":{"id":"cam","chain":[{"__typename":"AffineCalibration2d",'
					+ '"transform":{"m11":2,"m12":0,"m13":0,"m21":0,"m22":2,"m23":0,"m31":10,"m32":0,"m33":1}}],'
					+ '"argumentUnit":{"unitName":"mm"}}}}')

		calibrationService.loadCalibration("cam", calibration, storeResult, 16)

		tryCompare(testCase, "resultCount", 1)
		compare(lastResult, true)
		compare(calibration.calibrationId, "cam")
		compare(calibration.chain.length, 1)
		compare(calibration.argumentUnitName, "mm")

		let position = calibration.getPositionAt(Qt.point(1, 2))
		compare(position.x, 12)
		compare(position.y, 4)

		let request = GqlTestTransport.parseRequest(GqlTestTransport.requests()[0].body)
		compare(request.commandId, "GetCalibration")
		compare(request.params.input.calibrationId, "cam")
		compare(request.params.input.lutGridStep, 16)
	}

	function test_failedRequest(){
		GqlTestTransport.queueStatus("MeasureDistances", 500)

		calibrationService.measureDistances("cam", calibrationService.viewToLogical, [[Qt.point(0, 0), Qt.point(1, 1)]], storeResult)

		tryCompare(testCase, "resultCount", 1)
		compare(lastResult, null)
		compare(calibrationService.runningRequests, 0)
	}
}
