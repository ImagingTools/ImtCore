import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0

import imtcontrols 1.0


/**
	Axis-aligned rectangle as iview::CRectangleShape: when selected four corner tickers (TT_MOVE) move the corners,
	a corner cannot pass the opposite sides; the rectangle is touched on its edges (within the logical line width) and
	dragged there; it is never rotated. With a calibration the edges are drawn as curves through the calibrated corners
	(CRectangleShape::CalcPoints).
	The rectangle is points[0] (left, top), width and height.
*/
GraphicsShapeBase {
	id: rectangleShape

	property real width: 0
	property real height: 0
	property real radius: 0 // rounded corners, only without calibration
	property string color: Style.baseColor
	property string borderColor: Style.baseColor
	property real brashAlpha: 1
	property real penAlpha: 1

	hasTickers: true
	canSelect: true // interactive shapes of iview can be selected

	// The dragged corner (CRectangleShape::EditNode): -1 none, else the index in getCorners()
	readonly property int cornerNone: -1
	readonly property int cornerLeftTop: 0
	readonly property int cornerRightTop: 1
	readonly property int cornerRightBottom: 2
	readonly property int cornerLeftBottom: 3

	property int editNode: cornerNone
	property var referencePosition: Qt.point(0, 0)

	function getLeft(){
		return points.length > 0 ? points[0].x : 0
	}

	function getTop(){
		return points.length > 0 ? points[0].y : 0
	}

	function getRight(){
		return getLeft() + width
	}

	function getBottom(){
		return getTop() + height
	}

	// The corners in logical coordinates: left top, right top, right bottom, left bottom
	function getCorners(){
		let left = getLeft()
		let top = getTop()
		let right = getRight()
		let bottom = getBottom()

		return [Qt.point(left, top), Qt.point(right, top), Qt.point(right, bottom), Qt.point(left, bottom)]
	}

	function setRectangle(left, top, right, bottom){
		points = [Qt.point(left, top)]
		width = right - left
		height = bottom - top
	}

	// The corners on the screen and the control points of the edges between them (CRectangleShape::CalcPoints):
	// near each corner a point 1% along each adjacent edge, moved 43 times as far from the corner, so that
	// the cubic curves follow a nonlinear calibration
	function calcPoints(){
		let corners = getCorners()
		let screenCorners = []
		let ctrlsLeft = []
		let ctrlsRight = []
		for(let i = 0; i < 4; i++){
			let corner = corners[i]
			let previous = corners[(i + 3) % 4]
			let next = corners[(i + 1) % 4]
			let screenCorner = getScreenPosition(corner)
			let ctrlLeft = getScreenPosition(Qt.point(corner.x * 0.99 + previous.x * 0.01, corner.y * 0.99 + previous.y * 0.01))
			let ctrlRight = getScreenPosition(Qt.point(corner.x * 0.99 + next.x * 0.01, corner.y * 0.99 + next.y * 0.01))

			screenCorners.push(screenCorner)
			ctrlsLeft.push(Qt.point(ctrlLeft.x + (ctrlLeft.x - screenCorner.x) * 42, ctrlLeft.y + (ctrlLeft.y - screenCorner.y) * 42))
			ctrlsRight.push(Qt.point(ctrlRight.x + (ctrlRight.x - screenCorner.x) * 42, ctrlRight.y + (ctrlRight.y - screenCorner.y) * 42))
		}

		return {"corners": screenCorners, "ctrlsLeft": ctrlsLeft, "ctrlsRight": ctrlsRight}
	}

	function draw(ctx, transformMatrixArg){
		if(points.length < 1){
			return
		}

		let params_ = getParams()
		let radius_ = params_.radius !== undefined ? params_.radius : radius
		let screenPoints = calcPoints()

		ctx.save()
		ctx.fillStyle = params_.color !== undefined ? params_.color : color
		ctx.strokeStyle = params_.borderColor !== undefined ? params_.borderColor : borderColor
		ctx.lineWidth = params_.lineWidth !== undefined ? params_.lineWidth : 1

		addPath(ctx, screenPoints, radius_)
		ctx.globalAlpha = brashAlpha
		ctx.fill()
		ctx.globalAlpha = penAlpha
		ctx.stroke()
		ctx.globalAlpha = 1

		if(isSelected){
			ctx.strokeStyle = DesignScheme.selectionColor
			ctx.lineWidth = DesignScheme.selectionLineWidth
			addPath(ctx, screenPoints, radius_)
			ctx.stroke()
		}

		ctx.restore()

		if(isSelected && isEditablePosition){
			for(let i = 0; i < 4; i++){
				drawTicker(ctx, screenPoints.corners[i], DesignScheme.tickerMove)
			}
		}
	}

	function addPath(ctx, screenPoints, radiusArg){
		let corners = screenPoints.corners
		ctx.beginPath()

		// Rounded corners (no iview feature) only on a straight rectangle
		if(radiusArg > 0 && !hasCalibration){
			ctx.roundedRect(corners[0].x, corners[0].y, corners[2].x - corners[0].x, corners[2].y - corners[0].y, radiusArg, radiusArg)
			return
		}

		ctx.moveTo(corners[0].x, corners[0].y)
		for(let i = 0; i < 4; i++){
			let next = (i + 1) % 4
			let ctrl1 = screenPoints.ctrlsRight[i]
			let ctrl2 = screenPoints.ctrlsLeft[next]
			ctx.bezierCurveTo(ctrl1.x, ctrl1.y, ctrl2.x, ctrl2.y, corners[next].x, corners[next].y)
		}
		ctx.closePath()
	}

	// Ticker interface (CRectangleShape)

	function getTouchState(screenPosition){
		if(points.length < 1){
			return touchNone
		}

		if(isSelected){
			let corners = calcPoints().corners
			for(let i = 0; i < 4; i++){
				if(isInsideTicker(screenPosition, corners[i], DesignScheme.tickerMove)){
					return touchTicker
				}
			}
		}

		let localLineWidth = getLocalLineWidth(screenPosition)
		let position = getLogPosition(screenPosition)
		let corners = getCorners()
		for(let i = 0; i < 4; i++){
			if(AnalyticGeometry.distanceBetweenPointAndSegment2d(position, corners[i], corners[(i + 1) % 4]) < localLineWidth){
				return isEditablePosition ? touchDraggable : touchInactive
			}
		}

		return touchNone
	}

	function onTickerMouseButton(screenPosition, isDown){
		if(!isEditablePosition || points.length < 1){
			return false
		}

		if(isDown){
			let corners = calcPoints().corners
			editNode = cornerNone
			for(let i = 0; i < 4; i++){
				if(isInsideTicker(screenPosition, corners[i], DesignScheme.tickerMove)){
					editNode = i
					break
				}
			}

			if(editNode === cornerNone){
				endTickerDrag()

				return false
			}

			referencePosition = getLogPosition(screenPosition)
			beginTickerDrag()

			return true
		}

		editNode = cornerNone
		endTickerDrag()

		return false
	}

	// A corner follows the mouse but does not pass the opposite sides (CRectangleShape::OnMouseMove)
	function onTickerMouseMove(screenPosition){
		if(editNode === cornerNone || points.length < 1){
			return false
		}

		let position = getLogPosition(screenPosition)
		let deltaX = position.x - referencePosition.x
		let deltaY = position.y - referencePosition.y
		let left = getLeft()
		let top = getTop()
		let right = getRight()
		let bottom = getBottom()
		let corner = getCorners()[editNode]
		let newX = corner.x + deltaX
		let newY = corner.y + deltaY

		switch(editNode){
		case cornerLeftTop:
			newX = Math.min(newX, right)
			newY = Math.min(newY, bottom)
			setRectangle(newX, newY, right, bottom)
			break
		case cornerRightTop:
			newX = Math.max(newX, left)
			newY = Math.min(newY, bottom)
			setRectangle(left, newY, newX, bottom)
			break
		case cornerRightBottom:
			newX = Math.max(newX, left)
			newY = Math.max(newY, top)
			setRectangle(left, top, newX, newY)
			break
		case cornerLeftBottom:
			newX = Math.min(newX, right)
			newY = Math.max(newY, top)
			setRectangle(newX, top, right, newY)
			break
		}

		// The reference keeps its offset to the corner, so a clamped corner follows again only from where it stopped
		referencePosition = Qt.point(newX + referencePosition.x - corner.x, newY + referencePosition.y - corner.y)
		updateModelChanges()

		return true
	}

	function beginLogDrag(logPosition){
		referencePosition = logPosition
	}

	function setLogDragPosition(logPosition){
		if(points.length < 1){
			return
		}

		let deltaX = logPosition.x - referencePosition.x
		let deltaY = logPosition.y - referencePosition.y
		points = [Qt.point(getLeft() + deltaX, getTop() + deltaY)]
		referencePosition = logPosition
		updateModelChanges()
	}

	// Older view interface

	function isInside(xArg, yArg){
		return getTouchState(Qt.point(xArg, yArg)) !== touchNone
	}

	function isInsideBoundingBox(xArg, yArg){
		return isInside(xArg, yArg)
	}

	function getBoundingBoxCoordinate(){
		return points.length > 0 ? points[0] : Qt.point(0, 0)
	}

	function getBoundingBoxWidth(){
		return width
	}

	function getBoundingBoxHeight(){
		return height
	}

	function getBoundingBoxPoints(){
		if(!points.length){
			return ({})
		}

		let corners = getCorners()

		return {
			"topLeftPoint": corners[0],
			"topRightPoint": corners[1],
			"bottomRightPoint": corners[2],
			"bottomLeftPoint": corners[3]
		}
	}

	function getBoundingBoxCornerPoints(isScreenPosition){
		let pointsObj = getBoundingBoxPoints()
		if(!isScreenPosition || !points.length){
			return pointsObj
		}

		return {
			"topLeftPoint": getScreenPosition(pointsObj.topLeftPoint),
			"topRightPoint": getScreenPosition(pointsObj.topRightPoint),
			"bottomRightPoint": getScreenPosition(pointsObj.bottomRightPoint),
			"bottomLeftPoint": getScreenPosition(pointsObj.bottomLeftPoint)
		}
	}

	// The older view moves the selected shapes by a screen delta
	function setCoordinateShift(deltaX, deltaY){
		if(points.length < 1){
			return
		}

		let screenPosition = getScreenPosition(points[0])
		beginLogDrag(points[0])
		setLogDragPosition(getLogPosition(Qt.point(screenPosition.x + deltaX, screenPosition.y + deltaY)))
	}
}
