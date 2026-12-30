import QtQuick 2.12


// A calibration as in AcfSln icalib (SDL Calibration2d, Sdl/imt2d/1.0/Calibration.sdl): it maps logical coordinates
// (e.g. mm) to positions of the view (pixels): getPositionAt; the inverse is getInvPositionAt.
// The models are computed with the formulas of the icalib classes, in the order of the chain:
//   affine       {"type": "affine", "transform": [m11, m12, m21, m22, m31, m32]}   icalib::CAffineCalibration2d
//   perspective  {"type": "perspective", "transform": [...], "axis": Qt.point}     icalib::CPerspectiveCalibration2d
//   lens         {"type": "lens", "center": Qt.point, "distortion": k, "scale": s} icalib::CSimpleLensCorrection
//   lut          {"type": "lut", "step": n, "columns": c, "rows": r, "values": [x, y, ...]} grid of icalib::CLUTCalibration2d
// The transform is laid out as QTransform: x' = m11 x + m21 y + m31, y' = m12 x + m22 y + m32.
// A function returns null (getDistance: -1) where the calibration is not defined, as the icalib function returns false.
QtObject {
	id: calibration

	property string calibrationId: ""
	property var chain: []

	property var argumentArea: null // rect in logical coordinates or null
	property var resultArea: null // rect in view coordinates or null
	property string argumentUnitName: ""
	property real argumentUnitFactor: 1
	property string resultUnitName: ""
	property real resultUnitFactor: 1

	readonly property real bigEpsilon: 1e-8 // I_BIG_EPSILON of ACF

	signal calibrationChanged()

	function isIdentity(){
		return chain.length === 0
	}

	// Takes the SDL Calibration2d
	function setFromSdl(sdlCalibration){
		let models = []
		let sdlChain = sdlCalibration.m_chain
		let count = sdlChain ? sdlChain.count : 0
		for(let i = 0; i < count; i++){
			let model = createModelFromSdl(sdlChain.get(i).item)
			if(model){
				models.push(model)
			}
			else{
				console.warn("GraphicsCalibration2d: unsupported calibration model in", sdlCalibration.m_id)
			}
		}

		calibrationId = sdlCalibration.m_id ? sdlCalibration.m_id : ""
		argumentArea = hasSdlValue(sdlCalibration, "m_argumentArea") ? getSdlRect(sdlCalibration.m_argumentArea) : null
		resultArea = hasSdlValue(sdlCalibration, "m_resultArea") ? getSdlRect(sdlCalibration.m_resultArea) : null
		argumentUnitName = hasSdlValue(sdlCalibration, "m_argumentUnit") ? sdlCalibration.m_argumentUnit.m_unitName : ""
		argumentUnitFactor = hasSdlValue(sdlCalibration, "m_argumentUnit") ? getUnitFactor(sdlCalibration.m_argumentUnit) : 1
		resultUnitName = hasSdlValue(sdlCalibration, "m_resultUnit") ? sdlCalibration.m_resultUnit.m_unitName : ""
		resultUnitFactor = hasSdlValue(sdlCalibration, "m_resultUnit") ? getUnitFactor(sdlCalibration.m_resultUnit) : 1
		chain = models

		calibrationChanged()
	}

	function hasSdlValue(sdlObject, propertyName){
		let value = sdlObject[propertyName]
		if(value === undefined || value === null){
			return false
		}

		return !(sdlObject._internal && sdlObject._internal.containsInRemoved && sdlObject._internal.containsInRemoved(propertyName))
	}

	function getSdlRect(sdlRectangle){
		let left = sdlRectangle.m_topLeft.m_x
		let top = sdlRectangle.m_topLeft.m_y

		return Qt.rect(left, top, sdlRectangle.m_bottomRight.m_x - left, sdlRectangle.m_bottomRight.m_y - top)
	}

	function getUnitFactor(sdlUnit){
		return hasSdlValue(sdlUnit, "m_displayMultiplicationFactor") ? sdlUnit.m_displayMultiplicationFactor : 1
	}

	function getSdlTransform(sdlTransform){
		return [sdlTransform.m_m11, sdlTransform.m_m12, sdlTransform.m_m21, sdlTransform.m_m22, sdlTransform.m_m31, sdlTransform.m_m32]
	}

	function createModelFromSdl(sdlModel){
		switch(sdlModel.__typename){
		case "AffineCalibration2d":
			return {"type": "affine", "transform": getSdlTransform(sdlModel.m_transform)}
		case "PerspectiveCalibration2d":
			return {"type": "perspective", "transform": getSdlTransform(sdlModel.m_affinePart),
				"axis": Qt.point(sdlModel.m_perspectiveAxis.m_x, sdlModel.m_perspectiveAxis.m_y)}
		case "SimpleLensCorrection":
			return {"type": "lens", "center": Qt.point(sdlModel.m_opticalCenter.m_x, sdlModel.m_opticalCenter.m_y),
				"distortion": sdlModel.m_distortionFactor, "scale": sdlModel.m_scaleFactor}
		case "LutCalibrationGrid":
			return {"type": "lut", "step": sdlModel.m_step, "columns": sdlModel.m_columns, "rows": sdlModel.m_rows,
				"values": getLutValues(sdlModel.m_values)}
		}

		return null
	}

	function getLutValues(sdlValues){
		let values = []
		if(!sdlValues){
			return values
		}

		let count = sdlValues.length !== undefined ? sdlValues.length : sdlValues.count
		for(let i = 0; i < count; i++){
			let value = sdlValues.length !== undefined ? sdlValues[i] : sdlValues.get(i).item
			values.push(value === undefined || value === null ? NaN : Number(value))
		}

		return values
	}

	// Mapping of the chain

	// Logical position -> view position (i2d::ICalibration2d::GetPositionAt)
	function getPositionAt(logPosition){
		let position = logPosition
		for(let i = 0; i < chain.length && position; i++){
			position = getModelPositionAt(chain[i], position)
		}

		return position ? Qt.point(position.x, position.y) : null
	}

	// View position -> logical position (i2d::ICalibration2d::GetInvPositionAt)
	function getInvPositionAt(viewPosition){
		let position = viewPosition
		for(let i = chain.length - 1; i >= 0 && position; i--){
			position = getModelInvPositionAt(chain[i], position)
		}

		return position ? Qt.point(position.x, position.y) : null
	}

	// Distance of two logical positions in the view (i2d::ITransformation2d::GetDistance); -1 if not defined
	function getDistance(logPosition1, logPosition2){
		for(let i = 0; i < chain.length; i++){
			if(chain[i].type === "lut"){
				return -1 // icalib::CLUTCalibration2d::GetDistance is not defined
			}
		}

		let position1 = getPositionAt(logPosition1)
		let position2 = getPositionAt(logPosition2)
		if(!position1 || !position2){
			return -1
		}

		return Math.sqrt((position1.x - position2.x) * (position1.x - position2.x) + (position1.y - position2.y) * (position1.y - position2.y))
	}

	// The affine transformation that approximates the calibration at the logical position
	// (i2d::ITransformation2d::GetLocalTransform): [m11, m12, m21, m22, m31, m32] or null
	function getLocalTransform(logPosition){
		let result = [1, 0, 0, 1, 0, 0]
		let position = logPosition
		for(let i = 0; i < chain.length; i++){
			let local = getModelLocalTransform(chain[i], position)
			if(!local){
				return null
			}

			result = multiplyTransforms(local, result)
			position = getModelPositionAt(chain[i], position)
			if(!position){
				return null
			}
		}

		return result
	}

	// Scale of the calibration near the logical position: view units per logical unit
	function getScaleAt(logPosition, logDistance){
		let delta = logDistance > 0 ? logDistance : 1
		let center = getPositionAt(logPosition)
		let right = getPositionAt(Qt.point(logPosition.x + delta, logPosition.y))
		let bottom = getPositionAt(Qt.point(logPosition.x, logPosition.y + delta))
		if(!center || !right || !bottom){
			return 0
		}

		let scaleX = Math.sqrt((right.x - center.x) * (right.x - center.x) + (right.y - center.y) * (right.y - center.y)) / delta
		let scaleY = Math.sqrt((bottom.x - center.x) * (bottom.x - center.x) + (bottom.y - center.y) * (bottom.y - center.y)) / delta

		return Math.max(scaleX, scaleY)
	}

	// Affine transformations [m11, m12, m21, m22, m31, m32]

	function applyTransform(transform, position){
		return Qt.point(transform[0] * position.x + transform[2] * position.y + transform[4],
						transform[1] * position.x + transform[3] * position.y + transform[5])
	}

	function applyInvTransform(transform, position){
		let det = transform[0] * transform[3] - transform[2] * transform[1]
		if(Math.abs(det) <= bigEpsilon){
			return null
		}

		let dx = position.x - transform[4]
		let dy = position.y - transform[5]

		return Qt.point((transform[3] * dx - transform[2] * dy) / det, (transform[0] * dy - transform[1] * dx) / det)
	}

	// first applied after second
	function multiplyTransforms(first, second){
		return [
			first[0] * second[0] + first[2] * second[1],
			first[1] * second[0] + first[3] * second[1],
			first[0] * second[2] + first[2] * second[3],
			first[1] * second[2] + first[3] * second[3],
			first[0] * second[4] + first[2] * second[5] + first[4],
			first[1] * second[4] + first[3] * second[5] + first[5]
		]
	}

	// Models

	function getModelPositionAt(model, position){
		switch(model.type){
		case "affine":
			return applyTransform(model.transform, position)
		case "perspective":
			return getPerspectivePositionAt(model, position)
		case "lens":
			return getLensPositionAt(model, position)
		case "lut":
			return getLutPositionAt(model, position)
		}

		return null
	}

	function getModelInvPositionAt(model, position){
		switch(model.type){
		case "affine":
			return applyInvTransform(model.transform, position)
		case "perspective":
			return getPerspectiveInvPositionAt(model, position)
		case "lens":
			return getLensInvPositionAt(model, position)
		case "lut":
			return getLutInvPositionAt(model, position)
		}

		return null
	}

	function getModelLocalTransform(model, position){
		switch(model.type){
		case "affine":
			return model.transform.slice()
		case "perspective":
			return getPerspectiveLocalTransform(model, position)
		case "lens":
			return getLensLocalTransform(model, position)
		}

		return null // icalib::CLUTCalibration2d::GetLocalTransform is not defined
	}

	// icalib::CPerspectiveCalibration2d

	function getPerspectivePositionAt(model, position){
		let divider = model.axis.x * position.x + model.axis.y * position.y + 1
		if(divider <= bigEpsilon){
			return null
		}

		let result = applyTransform(model.transform, position)

		return Qt.point(result.x / divider, result.y / divider)
	}

	function getPerspectiveInvPositionAt(model, position){
		let transform = model.transform
		let dx = position.x - transform[4]
		let dy = position.y - transform[5]

		// affine deformation - position * perspective axis^T
		let m00 = transform[0] - position.x * model.axis.x
		let m01 = transform[1] - position.y * model.axis.x
		let m10 = transform[2] - position.x * model.axis.y
		let m11 = transform[3] - position.y * model.axis.y
		let det = m00 * m11 - m01 * m10
		if(Math.abs(det) <= bigEpsilon){
			return null
		}

		return Qt.point((m11 * dx - m10 * dy) / det, (m00 * dy - m01 * dx) / det)
	}

	function getPerspectiveLocalTransform(model, position){
		let divider = model.axis.x * position.x + model.axis.y * position.y + 1
		if(divider <= bigEpsilon){
			return null
		}

		let transform = model.transform

		return [transform[0] / divider, transform[1] / divider, transform[2] / divider, transform[3] / divider,
				transform[4] / divider, transform[5] / divider]
	}

	// icalib::CSimpleLensCorrection

	function getLensPositionAt(model, position){
		let distance = Math.sqrt(position.x * position.x + position.y * position.y)
		if(distance * 2 * model.distortion * model.scale < -model.scale){
			return null
		}

		let factor = (1 + model.distortion * distance) * model.scale

		return Qt.point(model.center.x + position.x * factor, model.center.y + position.y * factor)
	}

	function getLensInvPositionAt(model, position){
		let normX = (position.x - model.center.x) / model.scale
		let normY = (position.y - model.center.y) / model.scale
		let distance = Math.sqrt(normX * normX + normY * normY)

		if(Math.abs(model.distortion) <= bigEpsilon){
			return Qt.point(normX, normY)
		}

		let delta = 1 + 4 * distance * model.distortion
		if(delta < 0){
			return null
		}

		if(distance <= 0){
			return Qt.point(0, 0)
		}

		let shouldDistance = (-1 + Math.sqrt(delta)) / (2 * model.distortion)

		return Qt.point(normX * shouldDistance / distance, normY * shouldDistance / distance)
	}

	// As icalib::CSimpleLensCorrection::GetLocalTransform (an approximation there)
	function getLensLocalTransform(model, position){
		let distance = Math.sqrt(position.x * position.x + position.y * position.y)
		if(distance * 2 * model.distortion * model.scale < -model.scale){
			return null
		}

		let factor = (1 + model.distortion * distance) * model.scale

		return [factor, 0, 0, factor, model.center.x + position.x * (factor - 1), model.center.y + position.y * (factor - 1)]
	}

	// Grid of icalib::CLUTCalibration2d: node (column, row) holds the logical position of the pixel (column, row) * step

	function getLutNode(model, column, row){
		let index = (row * model.columns + column) * 2
		let x = model.values[index]
		let y = model.values[index + 1]
		if(x === undefined || y === undefined || isNaN(x) || isNaN(y)){
			return null
		}

		return Qt.point(x, y)
	}

	// The four nodes of the grid cell and the position in it; null outside the grid
	function getLutCell(model, gridX, gridY){
		if(gridX < 0 || gridY < 0 || gridX > model.columns - 1 || gridY > model.rows - 1 || model.columns < 2 || model.rows < 2){
			return null
		}

		let column = Math.min(Math.floor(gridX), model.columns - 2)
		let row = Math.min(Math.floor(gridY), model.rows - 2)
		let node00 = getLutNode(model, column, row)
		let node10 = getLutNode(model, column + 1, row)
		let node01 = getLutNode(model, column, row + 1)
		let node11 = getLutNode(model, column + 1, row + 1)
		if(!node00 || !node10 || !node01 || !node11){
			return null
		}

		return {"column": column, "row": row, "alphaX": gridX - column, "alphaY": gridY - row,
			"node00": node00, "node10": node10, "node01": node01, "node11": node11}
	}

	function getLutCellValue(cell){
		let ax = cell.alphaX
		let ay = cell.alphaY

		return Qt.point(
					(cell.node00.x * (1 - ax) + cell.node10.x * ax) * (1 - ay) + (cell.node01.x * (1 - ax) + cell.node11.x * ax) * ay,
					(cell.node00.y * (1 - ax) + cell.node10.y * ax) * (1 - ay) + (cell.node01.y * (1 - ax) + cell.node11.y * ax) * ay)
	}

	// Pixel -> logical position: bilinear in the grid (as icalib::CLUTCalibration2d::GetInvPositionAt in the LUT)
	function getLutInvPositionAt(model, position){
		let cell = getLutCell(model, position.x / model.step, position.y / model.step)

		return cell ? getLutCellValue(cell) : null
	}

	// Logical position -> pixel: Newton steps on the bilinear interpolation. They start at the result of the previous
	// call (neighbouring positions, e.g. of the grid shape), else at the nearest node of the grid.
	function getLutPositionAt(model, position){
		let result = model.lastGridPosition ? solveLutPosition(model, position, model.lastGridPosition) : null
		if(!result){
			let start = findLutNearestNode(model, position)
			result = start ? solveLutPosition(model, position, start) : null
		}

		if(!result){
			return null
		}

		model.lastGridPosition = result

		return Qt.point(result.x * model.step, result.y * model.step)
	}

	// Grid coordinates of the logical position, null if the steps do not converge inside the grid
	function solveLutPosition(model, position, start){
		let gridX = start.x
		let gridY = start.y
		let isConverged = false
		for(let iteration = 0; iteration < 30 && !isConverged; iteration++){
			let cell = getLutCell(model, Math.min(Math.max(gridX, 0), model.columns - 1), Math.min(Math.max(gridY, 0), model.rows - 1))
			if(!cell){
				return null
			}

			let value = getLutCellValue(cell)
			let errorX = value.x - position.x
			let errorY = value.y - position.y

			// Derivatives of the bilinear interpolation by the grid coordinates
			let ax = cell.alphaX
			let ay = cell.alphaY
			let dxdu = (cell.node10.x - cell.node00.x) * (1 - ay) + (cell.node11.x - cell.node01.x) * ay
			let dydu = (cell.node10.y - cell.node00.y) * (1 - ay) + (cell.node11.y - cell.node01.y) * ay
			let dxdv = (cell.node01.x - cell.node00.x) * (1 - ax) + (cell.node11.x - cell.node10.x) * ax
			let dydv = (cell.node01.y - cell.node00.y) * (1 - ax) + (cell.node11.y - cell.node10.y) * ax
			let det = dxdu * dydv - dxdv * dydu
			if(Math.abs(det) <= 1e-15){
				return null
			}

			let stepU = (dydv * errorX - dxdv * errorY) / det
			let stepV = (dxdu * errorY - dydu * errorX) / det
			gridX = cell.column + ax - stepU
			gridY = cell.row + ay - stepV

			isConverged = Math.abs(stepU) < 1e-10 && Math.abs(stepV) < 1e-10
		}

		if(!isConverged || gridX < -1e-9 || gridY < -1e-9 || gridX > model.columns - 1 + 1e-9 || gridY > model.rows - 1 + 1e-9){
			return null
		}

		return Qt.point(gridX, gridY)
	}

	// Grid coordinates of the defined node nearest to the logical position
	function findLutNearestNode(model, position){
		let best = null
		let bestDistance = Infinity
		for(let row = 0; row < model.rows; row++){
			for(let column = 0; column < model.columns; column++){
				let node = getLutNode(model, column, row)
				if(node){
					let distance = (node.x - position.x) * (node.x - position.x) + (node.y - position.y) * (node.y - position.y)
					if(distance < bestDistance){
						bestDistance = distance
						best = Qt.point(column, row)
					}
				}
			}
		}

		return best
	}
}
