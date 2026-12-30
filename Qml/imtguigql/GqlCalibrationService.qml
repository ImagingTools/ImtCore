import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0
import imtcontrols 1.0
import imtguigql 1.0
import imt2dCalibrationSdl 1.0
import imt2dCalibrationMeasurementSdl 1.0


/**
	Calibrations from the server (Sdl/imt2d/1.0/CalibrationMeasurement.sdl, imt2dgql::CCalibrationControllerComp):
	- loadCalibration: the calibration for the display into a GraphicsCalibration2d (a LUT as sampled grid);
	- transformPositions, measureDistances: exact results with the original calibration on the server. The client
	  calculates for the display only; measurements in logical units are taken from here.
	The results are given to the callback; on an error the callback gets null.

	Usage:
		GqlCalibrationService {
			id: calibrationService
		}

		calibrationService.measureDistances("camera1", "VIEW_TO_LOGICAL", [[Qt.point(10, 20), Qt.point(300, 40)]],
			function(result){
				if (result && result.distances[0] !== null){
					console.log(result.distances[0], result.unitName)
				}
			})
*/
QtObject {
	id: root

	property string permissionPath: ""

	// Requests that are waiting for the answer
	property int runningRequests: 0

	readonly property string logicalToView: "LOGICAL_TO_VIEW"
	readonly property string viewToLogical: "VIEW_TO_LOGICAL"

	function getHeaders(){
		return {}
	}

	// Loads the calibration into the GraphicsCalibration2d; callback(isLoaded). lutGridStep: pixels, 0: server default
	function loadCalibration(calibrationId, calibration, callback, lutGridStep){
		let input = getCalibrationInputComp.createObject(root)
		input.m_calibrationId = calibrationId
		if (lutGridStep !== undefined && lutGridStep > 0){
			input.m_lutGridStep = lutGridStep
		}

		sendRequest(Imt2dCalibrationMeasurementSdlCommandIds.s_getCalibration, calibration2dComp, input, function(sdlCalibration){
			if (sdlCalibration && calibration){
				calibration.setFromSdl(sdlCalibration)
			}

			if (callback){
				callback(sdlCalibration ? true : false)
			}
		})
	}

	// positions: [Qt.point]; callback({"positions": [point or null], "unitName", "unitFactor"}) or callback(null)
	function transformPositions(calibrationId, direction, positions, callback){
		let input = transformPositionsInputComp.createObject(root)
		input.m_calibrationId = calibrationId
		input.m_direction = direction
		input.emplacePositions()
		for (let i = 0; i < positions.length; i++){
			let sdlPosition = input.createPositionsArrayElement()
			sdlPosition.m_x = positions[i].x
			sdlPosition.m_y = positions[i].y
			input.m_positions.appendElement(sdlPosition)
		}

		sendRequest(Imt2dCalibrationMeasurementSdlCommandIds.s_transformPositions, transformedPositionsComp, input, function(sdlResult){
			if (!callback){
				return
			}

			if (!sdlResult){
				callback(null)

				return
			}

			let result = createResult(sdlResult)
			result.positions = []
			let count = sdlResult.m_positions ? sdlResult.m_positions.count : 0
			for (let i = 0; i < count; i++){
				let sdlPosition = sdlResult.m_positions.get(i).item
				result.positions.push(sdlPosition && sdlPosition.hasPosition() ? Qt.point(sdlPosition.m_position.m_x, sdlPosition.m_position.m_y) : null)
			}

			callback(result)
		})
	}

	// lines: [[point1, point2]]; callback({"distances": [number or null], "unitName", "unitFactor"}) or callback(null)
	function measureDistances(calibrationId, direction, lines, callback){
		let input = measureDistancesInputComp.createObject(root)
		input.m_calibrationId = calibrationId
		input.m_direction = direction
		input.emplaceLines()
		for (let i = 0; i < lines.length; i++){
			let sdlLine = input.createLinesArrayElement()
			sdlLine.emplacePoint1()
			sdlLine.m_point1.m_x = lines[i][0].x
			sdlLine.m_point1.m_y = lines[i][0].y
			sdlLine.emplacePoint2()
			sdlLine.m_point2.m_x = lines[i][1].x
			sdlLine.m_point2.m_y = lines[i][1].y
			input.m_lines.appendElement(sdlLine)
		}

		sendRequest(Imt2dCalibrationMeasurementSdlCommandIds.s_measureDistances, measuredDistancesComp, input, function(sdlResult){
			if (!callback){
				return
			}

			if (!sdlResult){
				callback(null)

				return
			}

			let result = createResult(sdlResult)
			result.distances = []
			let count = sdlResult.m_distances ? sdlResult.m_distances.count : 0
			for (let i = 0; i < count; i++){
				let sdlDistance = sdlResult.m_distances.get(i).item
				// A number is never missing in QML (0 by default): isMeasured tells it
				result.distances.push(sdlDistance && sdlDistance.m_isMeasured ? sdlDistance.m_distance : null)
			}

			callback(result)
		})
	}

	// The unit of the results; unitFactor: imath::IUnitInfo::GetDisplayMultiplicationFactor
	function createResult(sdlResult){
		let result = {"unitName": "", "unitFactor": 1}
		if (sdlResult.hasUnit && sdlResult.hasUnit()){
			result.unitName = sdlResult.m_unit.m_unitName
			// A missing number is 0 in QML: no factor
			if (sdlResult.m_unit.m_displayMultiplicationFactor){
				result.unitFactor = sdlResult.m_unit.m_displayMultiplicationFactor
			}
		}

		return result
	}

	function sendRequest(commandId, resultComp, input, handler){
		let request = requestComp.createObject(root, {"gqlCommandId": commandId, "sdlObjectComp": resultComp, "handler": handler})
		runningRequests++
		request.send(input)

		input.destroy()
	}

	function onRequestFinished(request, status){
		runningRequests--

		let handler = request.handler
		let sdlObject = status === 1 ? request.sdlObject : null
		handler(sdlObject)

		request.destroy()
	}

	property Component getCalibrationInputComp: Component {
		GetCalibrationInput {}
	}

	property Component transformPositionsInputComp: Component {
		TransformPositionsInput {}
	}

	property Component measureDistancesInputComp: Component {
		MeasureDistancesInput {}
	}

	property Component calibration2dComp: Component {
		Calibration2d {}
	}

	property Component transformedPositionsComp: Component {
		TransformedPositions {}
	}

	property Component measuredDistancesComp: Component {
		MeasuredDistances {}
	}

	property Component requestComp: Component {
		GqlSdlRequestSender {
			id: calibrationRequest

			property var handler: null

			permissionPath: root.permissionPath

			onFinished: {
				root.onRequestFinished(calibrationRequest, status)
			}

			function getHeaders(){
				return root.getHeaders()
			}

			function onError(message, type){
				console.warn("GqlCalibrationService:", message)
				calibrationRequest.finished(-1)
			}
		}
	}
}
