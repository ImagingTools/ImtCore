import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0

import imtcontrols 1.0


// The grid of the display calibration in logical units (e.g. mm), as icalibgui::CGeneralCalibrationShape::Draw:
// - the visible area is projected back at 11 x 11 points (getInvPositionAt), limited to the argument area;
// - the grid distance is 10^ceil(log10(minGridDistance)) or half of it, in logical units so that two lines are at least
//   minGridDistance screen pixels apart; every levels[0]-th and levels[1]-th line is stronger (5/10 or 2/20);
// - the nodes are drawn at getPositionAt, so a nonlinear calibration gives curved lines.
// It lies in the layer "calibration" of GraphicsView (see GraphicsView.displayCalibration).
GraphicsShapeBase {
	id: gridShape

	// GraphicsCalibration2d; null: the display calibration of the view
	property var gridCalibration: null

	property real minGridDistance: viewItem && viewItem.minGridDistance !== undefined ? viewItem.minGridDistance : 10

	// Pens of iview::IColorSchema SP_GUIDELINE3, SP_GUIDELINE2 and SP_GUIDELINE1 (ACF default: red with alpha 30, 60, 80)
	property string level0Color: "rgba(255, 0, 0, 0.118)"
	property string level1Color: "rgba(255, 0, 0, 0.235)"
	property string level2Color: "rgba(255, 0, 0, 0.314)"
	property real lineWidth: 1

	function getGridCalibration(){
		if(gridCalibration){
			return gridCalibration
		}

		return viewItem && viewItem.displayCalibration ? viewItem.displayCalibration : null
	}

	// Screen pixels per view unit, as i2d::CMatrix2d::GetApproxScale (Frobenius norm / sqrt(2))
	function getViewScale(){
		let matrix = getScreenTransform().matrix

		return Math.sqrt((matrix[0][0] * matrix[0][0] + matrix[0][1] * matrix[0][1] + matrix[1][0] * matrix[1][0] + matrix[1][1] * matrix[1][1]) / 2)
	}

	// The logical area of the grid: the visible area projected back, limited to the argument area
	function getGridBounds(calibrationArg, viewWidth, viewHeight){
		let projected = null
		for(let y = 0; y <= 10; y++){
			for(let x = 0; x <= 10; x++){
				let viewPosition = getLogPosition(Qt.point(viewWidth * x / 10, viewHeight * y / 10))
				let logPosition = calibrationArg.getInvPositionAt(viewPosition)
				if(logPosition){
					if(projected){
						projected.left = Math.min(projected.left, logPosition.x)
						projected.top = Math.min(projected.top, logPosition.y)
						projected.right = Math.max(projected.right, logPosition.x)
						projected.bottom = Math.max(projected.bottom, logPosition.y)
					}
					else{
						projected = {"left": logPosition.x, "top": logPosition.y, "right": logPosition.x, "bottom": logPosition.y}
					}
				}
			}
		}

		let isProjectedEmpty = !projected || projected.left === projected.right || projected.top === projected.bottom

		let area = calibrationArg.argumentArea
		if(area){
			let bounds = {"left": area.x, "top": area.y, "right": area.x + area.width, "bottom": area.y + area.height}
			if(!isProjectedEmpty){
				bounds = {
					"left": Math.max(bounds.left, projected.left),
					"top": Math.max(bounds.top, projected.top),
					"right": Math.min(bounds.right, projected.right),
					"bottom": Math.min(bounds.bottom, projected.bottom)
				}
				if(bounds.left > bounds.right || bounds.top > bounds.bottom){
					bounds = {"left": 0, "top": 0, "right": 0, "bottom": 0}
				}
			}

			return bounds
		}

		if(!isProjectedEmpty){
			return projected
		}

		return {"left": -1000, "top": -1000, "right": 9000, "bottom": 9000}
	}

	// The grid of the visible area: {"grid", "levels", "firstIndexX", "lastIndexX", "firstIndexY", "lastIndexY"} or null
	function calculateGrid(calibrationArg, viewWidth, viewHeight){
		let bounds = getGridBounds(calibrationArg, viewWidth, viewHeight)

		// As in ACF: the middle half of the bounds, its corners in swapped order
		let small = {
			"left": bounds.left * 0.25 + bounds.right * 0.75,
			"top": bounds.top * 0.25 + bounds.bottom * 0.75,
			"right": bounds.left * 0.75 + bounds.right * 0.25,
			"bottom": bounds.top * 0.75 + bounds.bottom * 0.25
		}
		let smallWidth = small.right - small.left
		let smallHeight = small.bottom - small.top
		let centerX = (small.left + small.right) * 0.5
		let centerY = (small.top + small.bottom) * 0.5

		let viewLeftCenter = calibrationArg.getPositionAt(Qt.point(small.left, centerY))
		let viewRightCenter = calibrationArg.getPositionAt(Qt.point(small.right, centerY))
		let viewTopCenter = calibrationArg.getPositionAt(Qt.point(centerX, small.top))
		let viewBottomCenter = calibrationArg.getPositionAt(Qt.point(centerX, small.bottom))
		if(!viewLeftCenter || !viewRightCenter || !viewTopCenter || !viewBottomCenter){
			return null
		}

		let calibScale = Math.abs(Math.max(getDistance(viewLeftCenter, viewRightCenter) / smallWidth,
										   getDistance(viewTopCenter, viewBottomCenter) / smallHeight))
		let viewScale = getViewScale()
		if(!(calibScale > 0) || !(viewScale > 0) || !isFinite(calibScale)){
			return null
		}

		let levels = [5, 10]
		let minDistance = minGridDistance / (viewScale * calibScale)
		let grid = Math.pow(10, Math.ceil(Math.log(minDistance) / Math.LN10))
		if(grid * 0.5 >= minDistance){
			grid *= 0.5
			levels = [2, 20]
		}

		let result = {
			"grid": grid,
			"levels": levels,
			"firstIndexX": Math.floor(bounds.left / grid),
			"lastIndexX": Math.ceil(bounds.right / grid),
			"firstIndexY": Math.floor(bounds.top / grid),
			"lastIndexY": Math.ceil(bounds.bottom / grid)
		}

		if(result.firstIndexX >= result.lastIndexX || result.firstIndexY >= result.lastIndexY){
			return null
		}

		return result
	}

	function getDistance(point1, point2){
		return Math.sqrt((point1.x - point2.x) * (point1.x - point2.x) + (point1.y - point2.y) * (point1.y - point2.y))
	}

	// The level of a line with the index: 2 (every levels[1]-th line), 1 (every levels[0]-th line) or 0
	function getLineLevel(index, levels){
		if(index % levels[1] === 0){
			return 2
		}

		if(index % levels[0] === 0){
			return 1
		}

		return 0
	}

	// The lines of the grid on the screen: three lists (levels 0, 1, 2) of [point1, point2]
	function getGridLines(calibrationArg, gridInfo){
		// Screen positions of the nodes; null where the calibration is not defined
		let columns = gridInfo.lastIndexX - gridInfo.firstIndexX + 1
		let rows = gridInfo.lastIndexY - gridInfo.firstIndexY + 1
		let nodes = []
		for(let indexY = gridInfo.firstIndexY; indexY <= gridInfo.lastIndexY; indexY++){
			for(let indexX = gridInfo.firstIndexX; indexX <= gridInfo.lastIndexX; indexX++){
				let viewPosition = calibrationArg.getPositionAt(Qt.point(indexX * gridInfo.grid, indexY * gridInfo.grid))
				nodes.push(viewPosition ? getScreenPosition(viewPosition) : null)
			}
		}

		let lines = [[], [], []]
		for(let row = 0; row < rows; row++){
			for(let column = 0; column < columns; column++){
				let firstPoint = nodes[row * columns + column]
				if(!firstPoint){
					continue
				}

				// Horizontal line, its level by the row index
				if(column < columns - 1){
					let secondPoint = nodes[row * columns + column + 1]
					if(secondPoint){
						lines[getLineLevel(gridInfo.firstIndexY + row, gridInfo.levels)].push([firstPoint, secondPoint])
					}
				}

				// Vertical line, its level by the column index
				if(row < rows - 1){
					let secondPoint = nodes[(row + 1) * columns + column]
					if(secondPoint){
						lines[getLineLevel(gridInfo.firstIndexX + column, gridInfo.levels)].push([firstPoint, secondPoint])
					}
				}
			}
		}

		return lines
	}

	function draw(ctx, transformMatrixArg){
		let calibrationArg = getGridCalibration()
		if(!calibrationArg || !viewItem || (viewItem.isCalibrationGridVisible !== undefined && !viewItem.isCalibrationGridVisible)){
			return
		}

		let gridInfo = calculateGrid(calibrationArg, viewItem.width, viewItem.height)
		if(!gridInfo){
			return
		}

		let lines = getGridLines(calibrationArg, gridInfo)
		let colors = [level0Color, level1Color, level2Color]

		ctx.save()
		ctx.lineWidth = lineWidth
		ctx.globalAlpha = 1
		for(let level = 0; level < 3; level++){
			let levelLines = lines[level]
			if(levelLines.length === 0){
				continue
			}

			ctx.beginPath()
			ctx.strokeStyle = colors[level]
			for(let i = 0; i < levelLines.length; i++){
				ctx.moveTo(levelLines[i][0].x, levelLines[i][0].y)
				ctx.lineTo(levelLines[i][1].x, levelLines[i][1].y)
			}
			ctx.stroke()
		}

		ctx.restore()
	}

	function isInside(xArg, yArg){
		return false
	}
}
