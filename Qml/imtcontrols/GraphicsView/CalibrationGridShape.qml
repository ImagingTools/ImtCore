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
// As the calibration shapes of icalibgui it also fills the rulers of the view (GraphicsView.getTopRuler(),
// getLeftRuler(); iview::IViewRulersAccessor) while drawing; without a display calibration the rulers show pixels.
GraphicsShapeBase {
	id: gridShape

	// GraphicsCalibration2d; null: the display calibration of the view, else the identity
	property var gridCalibration: null

	property GraphicsCalibration2d identityCalibration: GraphicsCalibration2d {}

	// Screen pixels per ruler sample: nonlinear calibrations are followed piecewise linear
	property real rulerSampleDistance: 8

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

		return viewItem && viewItem.displayCalibration ? viewItem.displayCalibration : identityCalibration
	}

	function hasGridCalibration(){
		return gridCalibration || (viewItem && viewItem.displayCalibration) ? true : false
	}

	function getViewWidth(){
		return viewItem.viewportWidth !== undefined ? viewItem.viewportWidth : viewItem.width
	}

	function getViewHeight(){
		return viewItem.viewportHeight !== undefined ? viewItem.viewportHeight : viewItem.height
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

	// Rulers (iview::IRuler)

	// The level of a ruler mark: 0 (every levels[1]-th line, the most important), 1 (every levels[0]-th line) or 2
	function getRulerLevel(index, levels){
		return 2 - getLineLevel(index, levels)
	}

	// Logical positions along the screen line from point1 to point2: [{"t": relative position, "position": point}],
	// without the points where the calibration is not defined
	function getRulerSamples(calibrationArg, point1, point2){
		let length = Math.sqrt((point2.x - point1.x) * (point2.x - point1.x) + (point2.y - point1.y) * (point2.y - point1.y))
		let count = calibrationArg.isIdentity() || isAffineCalibration(calibrationArg) ? 1 : Math.max(1, Math.ceil(length / rulerSampleDistance))

		let samples = []
		for(let i = 0; i <= count; i++){
			let t = i / count
			let screenPosition = Qt.point(point1.x + (point2.x - point1.x) * t, point1.y + (point2.y - point1.y) * t)
			let logPosition = calibrationArg.getInvPositionAt(getLogPosition(screenPosition))
			if(logPosition){
				samples.push({"t": t, "position": logPosition})
			}
		}

		return samples
	}

	function isAffineCalibration(calibrationArg){
		let chain = calibrationArg.chain
		for(let i = 0; i < chain.length; i++){
			if(chain[i].type !== "affine"){
				return false
			}
		}

		return true
	}

	// The marks where the coordinate ("x" or "y") of the samples crosses a grid line:
	// [{"level", "mark": [relative position, value]}], ordered by the position
	function getRulerMarks(samples, coordinate, gridInfo){
		let result = []
		let found = {}
		for(let i = 1; i < samples.length; i++){
			let sample1 = samples[i - 1]
			let sample2 = samples[i]
			let value1 = sample1.position[coordinate]
			let value2 = sample2.position[coordinate]
			if(value1 === value2){
				continue
			}

			let firstIndex = Math.ceil(Math.min(value1, value2) / gridInfo.grid)
			let lastIndex = Math.floor(Math.max(value1, value2) / gridInfo.grid)
			for(let index = firstIndex; index <= lastIndex; index++){
				let value = index * gridInfo.grid
				let t = sample1.t + (sample2.t - sample1.t) * (value - value1) / (value2 - value1)

				// A grid line through a sample belongs to both of its segments
				let key = index + ":" + Math.round(t * 1e6)
				if(found[key]){
					continue
				}
				found[key] = true

				result.push({"level": getRulerLevel(index, gridInfo.levels), "mark": [t, value]})
			}
		}

		result.sort(function(mark1, mark2){ return mark1.mark[0] - mark2.mark[0] })

		return result
	}

	// Fills the rulers of the view as icalibgui::CAffiniteCalibrationShape/CPerspectiveCalibrationShape::Draw:
	// three levels, the marks where the grid lines cross the edges of the view. The top ruler shows the logical
	// coordinate that changes more along the top edge (x without rotation), the left ruler the other one.
	function updateRulers(calibrationArg, gridInfo, viewWidth, viewHeight){
		let topRuler = viewItem.getTopRuler ? viewItem.getTopRuler() : null
		let leftRuler = viewItem.getLeftRuler ? viewItem.getLeftRuler() : null
		if(!topRuler && !leftRuler){
			return
		}

		let rulers = [topRuler, leftRuler]
		for(let i = 0; i < rulers.length; i++){
			if(rulers[i]){
				if(rulers[i].getLevelsCount() < 3){
					rulers[i].setLevelsCount(3)
				}
				rulers[i].clear()
			}
		}

		if(gridInfo){
			let topSamples = getRulerSamples(calibrationArg, Qt.point(0, 0), Qt.point(viewWidth, 0))
			let leftSamples = getRulerSamples(calibrationArg, Qt.point(0, 0), Qt.point(0, viewHeight))

			let isSwapped = false
			if(topSamples.length >= 2){
				let first = topSamples[0].position
				let last = topSamples[topSamples.length - 1].position
				isSwapped = Math.abs(last.y - first.y) > Math.abs(last.x - first.x)
			}

			let rulerSamples = [topSamples, leftSamples]
			let coordinates = isSwapped ? ["y", "x"] : ["x", "y"]
			for(let i = 0; i < rulers.length; i++){
				if(!rulers[i]){
					continue
				}

				let marks = getRulerMarks(rulerSamples[i], coordinates[i], gridInfo)
				for(let j = 0; j < marks.length; j++){
					rulers[i].insertMark(marks[j].level, marks[j].mark)
				}
			}
		}

		for(let i = 0; i < rulers.length; i++){
			if(rulers[i]){
				rulers[i].rulerChanged()
			}
		}
	}

	function draw(ctx, transformMatrixArg){
		if(!viewItem){
			return
		}

		let calibrationArg = getGridCalibration()
		let viewWidth = getViewWidth()
		let viewHeight = getViewHeight()
		let gridInfo = calculateGrid(calibrationArg, viewWidth, viewHeight)

		updateRulers(calibrationArg, gridInfo, viewWidth, viewHeight)

		let isGridVisible = viewItem.isCalibrationGridVisible === undefined || viewItem.isCalibrationGridVisible
		if(!gridInfo || !isGridVisible || !hasGridCalibration()){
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
