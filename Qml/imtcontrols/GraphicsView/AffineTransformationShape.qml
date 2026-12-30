import QtQuick 2.12

import imtcontrols 1.0


/**
	An affine transformation as iview::CAffineTransformation2dShape (i2d::CAffineTransformation2d): the base coordinate
	system (axes of 100 units, Y up) in cyan, the transformed one in blue and five control points on the transformed
	system: 1 origin (move), 2 end of X (scale X), 3 end of Y (scale Y), 4 corner (scale both), 5 middle (rotate).
	The transformation maps p to translation + axisX * p.x + axisY * p.y.

	Deviations from ACF, which are errors there: the control points are touched at their screen positions (ACF takes
	the logical positions as screen positions) and point 5 rotates (ACF computes the old and the new angle from the same
	vector, so the angle never changes). A control point is taken by its ticker box, as it is touched.
*/
GraphicsShapeBase {
	id: affineShape

	property var translation: Qt.point(0, 0)
	property var axisX: Qt.point(1, 0)
	property var axisY: Qt.point(0, 1)

	readonly property int pointNone: 0
	readonly property int point1: 1
	readonly property int point2: 2
	readonly property int point3: 4
	readonly property int point4: 8
	readonly property int point5: 16
	readonly property int allPoints: 31
	property int activeControlPoints: allPoints
	property int currentPoint: pointNone

	property string baseSystemColor: "#00ffff"
	property string transformedSystemColor: "#0000ff"
	property string offsetsColor: "brown"

	readonly property real baseScale: 100
	readonly property int activePointsCount: 5

	property var referencePosition: Qt.point(0, 0)

	hasTickers: true
	canSelect: true

	// CAffineTransformation2dShape::GetControlPoints
	function getControlPoints(){
		let result = []
		result[0] = Qt.point(0, 0)
		result[1] = Qt.point(baseScale, 0)
		result[2] = Qt.point(0, -baseScale)
		result[3] = Qt.point(result[1].x + result[2].x - result[0].x, result[1].y + result[2].y - result[0].y)
		result[4] = Qt.point((result[3].x + result[0].x) / 2, (result[3].y + result[0].y) / 2)
		let tipLength1 = baseScale / 20
		let tipLength2 = 0.7 * tipLength1
		let tipWidth = 0.3 * tipLength1
		result[5] = Qt.point(result[1].x - tipLength1, result[1].y - tipWidth)
		result[6] = Qt.point(result[1].x - tipLength2, result[1].y)
		result[7] = Qt.point(result[1].x - tipLength1, result[1].y + tipWidth)
		result[8] = Qt.point(result[2].x - tipWidth, result[2].y + tipLength1)
		result[9] = Qt.point(result[2].x, result[2].y + tipLength2)
		result[10] = Qt.point(result[2].x + tipWidth, result[2].y + tipLength1)

		return result
	}

	function getValueAt(position){
		return Qt.point(translation.x + axisX.x * position.x + axisY.x * position.y,
						translation.y + axisX.y * position.x + axisY.y * position.y)
	}

	function getTransformedPoints(){
		let controlPoints = getControlPoints()
		let result = []
		for(let i = 0; i < controlPoints.length; i++){
			result.push(getValueAt(controlPoints[i]))
		}

		return result
	}

	function getScreenPoints(logPoints){
		let result = []
		for(let i = 0; i < logPoints.length; i++){
			result.push(getScreenPosition(logPoints[i]))
		}

		return result
	}

	function isPointActive(index){
		return (activeControlPoints & (1 << index)) !== 0
	}

	// The active control point at the screen position (the last one, as in BeginLogDrag), -1 if none
	function findControlPoint(screenPosition){
		let screenPoints = getScreenPoints(getTransformedPoints())
		let found = -1
		for(let i = 0; i < activePointsCount; i++){
			if(isPointActive(i) && isInsideTicker(screenPosition, screenPoints[i], DesignScheme.tickerNormal)){
				found = i
			}
		}

		return found
	}

	// CAffineTransformation2dShape::IsTouched: only the control points, all of them draggable
	function getTouchState(screenPosition){
		return findControlPoint(screenPosition) >= 0 ? touchDraggable : touchNone
	}

	function beginLogDrag(logPosition){
		referencePosition = logPosition
		let index = findControlPoint(getScreenPosition(logPosition))
		currentPoint = index >= 0 ? (1 << index) : pointNone
	}

	function getDistance(first, second){
		return Math.sqrt((first.x - second.x) * (first.x - second.x) + (first.y - second.y) * (first.y - second.y))
	}

	// CAffineTransformation2dShape::SetLogDragPosition: the transformation is set again from translation, angle, scale
	function setLogDragPosition(logPosition){
		if(!isEditablePosition){
			return
		}

		let offset = Qt.point(logPosition.x - referencePosition.x, logPosition.y - referencePosition.y)
		let points_ = getTransformedPoints()
		let newTranslation = points_[0]
		let angle = Math.atan2(points_[1].y - points_[0].y, points_[1].x - points_[0].x)
		let scaleX = getDistance(points_[1], points_[0]) / baseScale
		let scaleY = getDistance(points_[2], points_[0]) / baseScale

		switch(currentPoint){
		case point1:
			newTranslation = Qt.point(newTranslation.x + offset.x, newTranslation.y + offset.y)
			break

		case point2:
			scaleX = getDistance(Qt.point(points_[1].x + offset.x, points_[1].y + offset.y), points_[0]) / baseScale
			break

		case point3:
			scaleY = getDistance(Qt.point(points_[2].x + offset.x, points_[2].y + offset.y), points_[0]) / baseScale
			break

		case point4:
			let oldDiameter = getDistance(points_[3], points_[0])
			let newDiameter = getDistance(Qt.point(points_[3].x + offset.x, points_[3].y + offset.y), points_[0])
			if(oldDiameter > 0){
				scaleX *= newDiameter / oldDiameter
				scaleY *= newDiameter / oldDiameter
			}
			break

		case point5:
			let relative = Qt.point(points_[4].x - points_[0].x, points_[4].y - points_[0].y)
			let oldAngle = Math.atan2(relative.y, relative.x)
			let newAngle = Math.atan2(relative.y + offset.y, relative.x + offset.x)
			angle += newAngle - oldAngle
			break

		default:
			return
		}

		// CAffine2d::Reset(translation, angle, scale)
		let cos = Math.cos(angle)
		let sin = Math.sin(angle)
		translation = newTranslation
		axisX = Qt.point(cos * scaleX, sin * scaleX)
		axisY = Qt.point(-sin * scaleY, cos * scaleY)
		updateModelChanges()
		referencePosition = logPosition
	}

	function drawSystem(ctx, screenPoints, color){
		ctx.strokeStyle = color
		ctx.fillStyle = color
		ctx.beginPath()
		ctx.moveTo(screenPoints[0].x, screenPoints[0].y)
		ctx.lineTo(screenPoints[1].x, screenPoints[1].y)
		ctx.moveTo(screenPoints[0].x, screenPoints[0].y)
		ctx.lineTo(screenPoints[2].x, screenPoints[2].y)
		ctx.stroke()

		let tips = [[1, 5, 6, 7], [2, 8, 9, 10]]
		for(let i = 0; i < tips.length; i++){
			ctx.beginPath()
			ctx.moveTo(screenPoints[tips[i][0]].x, screenPoints[tips[i][0]].y)
			for(let j = 1; j < 4; j++){
				ctx.lineTo(screenPoints[tips[i][j]].x, screenPoints[tips[i][j]].y)
			}
			ctx.closePath()
			ctx.fill()
			ctx.stroke()
		}
	}

	// CAffineTransformation2dShape::Draw
	function draw(ctx, transformMatrixArg){
		let screenPoints = getScreenPoints(getControlPoints())
		let transformedScreenPoints = getScreenPoints(getTransformedPoints())

		ctx.save()
		ctx.lineWidth = 1
		drawSystem(ctx, screenPoints, baseSystemColor)
		drawSystem(ctx, transformedScreenPoints, transformedSystemColor)

		ctx.setLineDash([1, 2])
		ctx.strokeStyle = offsetsColor
		ctx.beginPath()
		for(let i = 0; i < 3; i++){
			ctx.moveTo(screenPoints[i].x, screenPoints[i].y)
			ctx.lineTo(transformedScreenPoints[i].x, transformedScreenPoints[i].y)
		}
		ctx.stroke()

		ctx.strokeStyle = transformedSystemColor
		ctx.beginPath()
		for(let i = 0; i < 3; i++){
			ctx.moveTo(transformedScreenPoints[i].x, transformedScreenPoints[i].y)
			ctx.lineTo(transformedScreenPoints[3].x, transformedScreenPoints[3].y)
		}
		ctx.stroke()
		ctx.setLineDash([])

		for(let i = 0; i < activePointsCount; i++){
			let point = transformedScreenPoints[i]
			if(!isPointActive(i)){
				ctx.strokeStyle = transformedSystemColor
				ctx.beginPath()
				ctx.arc(point.x, point.y, 5, 0, 2 * Math.PI)
				ctx.stroke()
			}
			else if(i === 4){
				drawTicker(ctx, point, DesignScheme.tickerRotate)
			}
			else if(i === 0){
				drawTicker(ctx, point, DesignScheme.tickerMove)
			}
			else{
				drawTicker(ctx, point, DesignScheme.tickerNormal)
			}
		}
		ctx.restore()
	}

	// Older view interface

	function isInside(xArg, yArg){
		return getTouchState(Qt.point(xArg, yArg)) !== touchNone
	}

	function getBoundingBoxPoints(){
		let logPoints = getTransformedPoints()
		let minX = logPoints[0].x
		let maxX = minX
		let minY = logPoints[0].y
		let maxY = minY
		for(let i = 1; i < activePointsCount; i++){
			minX = Math.min(minX, logPoints[i].x)
			maxX = Math.max(maxX, logPoints[i].x)
			minY = Math.min(minY, logPoints[i].y)
			maxY = Math.max(maxY, logPoints[i].y)
		}

		return {
			"topLeftPoint": Qt.point(minX, minY),
			"topRightPoint": Qt.point(maxX, minY),
			"bottomRightPoint": Qt.point(maxX, maxY),
			"bottomLeftPoint": Qt.point(minX, maxY)
		}
	}
}
