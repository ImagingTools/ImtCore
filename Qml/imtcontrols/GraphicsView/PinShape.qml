import QtQuick 2.12

import imtcontrols 1.0


/**
	A position as iview::CPinShape: a ticker at center that is touched (TT_MOVE ticker if the position is editable)
	and moves the position, selected or not. Base of the circle and the annulus shapes, which show the pin if
	isCenterVisible.
*/
GraphicsShapeBase {
	id: pinShape

	property var center: Qt.point(0, 0)
	property var referencePosition: Qt.point(0, 0)

	hasTickers: true
	canSelect: true // interactive shapes of iview can be selected

	// The ticker of the pin (CPinShape::Draw, CalcBoundingBox)
	function getPinTickerType(){
		if(isSelected){
			return isEditablePosition ? DesignScheme.tickerMove : DesignScheme.tickerSelectedInactive
		}

		return DesignScheme.tickerInactive
	}

	// CPinShape::IsTouched
	function getPinTouchState(screenPosition){
		if(isInsideTicker(screenPosition, getScreenPosition(center), getPinTickerType())){
			return isEditablePosition ? touchTicker : touchInactive
		}

		return touchNone
	}

	// CPinShape::OnMouseButton: the pin ticker starts a ticker drag of the position
	function onPinMouseButton(screenPosition, isDown){
		if(!isEditablePosition){
			endTickerDrag()

			return false
		}

		if(isDown && isInsideTicker(screenPosition, getScreenPosition(center), DesignScheme.tickerMove)){
			let logPosition = getLogPosition(screenPosition)
			referencePosition = Qt.point(center.x - logPosition.x, center.y - logPosition.y)
			beginTickerDrag()

			return true
		}

		endTickerDrag()

		return false
	}

	// CPinShape::OnMouseMove
	function onPinMouseMove(screenPosition){
		if(!isEditablePosition){
			return false
		}

		let logPosition = getLogPosition(screenPosition)
		center = Qt.point(referencePosition.x + logPosition.x, referencePosition.y + logPosition.y)
		updateModelChanges()

		return true
	}

	// A circle around center as four cubic curves through calibrated points (CCircleShape::Draw, CAnnulusShape::Draw):
	// the curve points at angleOffset + k * 90 degrees, the control points 0.5523 * radius along the tangents
	function addBezierCircle(ctx, radius, angleOffset){
		let ctrlShift = radius * 0.5523
		let points_ = []
		let ctrlsBefore = []
		let ctrlsAfter = []
		for(let k = 0; k < 4; k++){
			let angle = angleOffset + k * Math.PI / 2
			let cos = Math.cos(angle)
			let sin = Math.sin(angle)
			let x = center.x + cos * radius
			let y = center.y + sin * radius
			points_.push(getScreenPosition(Qt.point(x, y)))
			ctrlsAfter.push(getScreenPosition(Qt.point(x - sin * ctrlShift, y + cos * ctrlShift)))
			ctrlsBefore.push(getScreenPosition(Qt.point(x + sin * ctrlShift, y - cos * ctrlShift)))
		}

		ctx.moveTo(points_[0].x, points_[0].y)
		for(let k = 0; k < 4; k++){
			let next = (k + 1) % 4
			ctx.bezierCurveTo(ctrlsAfter[k].x, ctrlsAfter[k].y, ctrlsBefore[next].x, ctrlsBefore[next].y, points_[next].x, points_[next].y)
		}
		ctx.closePath()
	}

	// The four positions on the circle at angleOffset + k * 90 degrees on the screen (the radius tickers)
	function getCircleTickers(radius, angleOffset){
		let tickers = []
		for(let k = 0; k < 4; k++){
			let angle = angleOffset + k * Math.PI / 2
			tickers.push(getScreenPosition(Qt.point(center.x + Math.cos(angle) * radius, center.y + Math.sin(angle) * radius)))
		}

		return tickers
	}

	function isAnyTickerTouched(screenPosition, tickers, tickerType){
		for(let i = 0; i < tickers.length; i++){
			if(isInsideTicker(screenPosition, tickers[i], tickerType)){
				return true
			}
		}

		return false
	}

	// The approximate scale of the view (CShapeBase::GetViewToScreenTransform().GetDeformMatrix().GetApproxScale())
	function getViewScale(){
		let matrix = getScreenTransform().matrix

		return getApproxScale(matrix[0][0], matrix[0][1], matrix[1][0], matrix[1][1])
	}

	function drawPin(ctx){
		drawTicker(ctx, getScreenPosition(center), getPinTickerType())
	}

	function getTouchState(screenPosition){
		return getPinTouchState(screenPosition)
	}

	function onTickerMouseButton(screenPosition, isDown, button){
		return onPinMouseButton(screenPosition, isDown)
	}

	function onTickerMouseMove(screenPosition){
		return isTickerDragActive ? onPinMouseMove(screenPosition) : false
	}

	function draw(ctx, transformMatrixArg){
		drawPin(ctx)
	}

	// CPinShape::BeginLogDrag, SetLogDragPosition
	function beginLogDrag(logPosition){
		referencePosition = Qt.point(center.x - logPosition.x, center.y - logPosition.y)
	}

	function setLogDragPosition(logPosition){
		if(isEditablePosition){
			center = Qt.point(referencePosition.x + logPosition.x, referencePosition.y + logPosition.y)
			updateModelChanges()
		}
	}

	// Older view interface

	function isInside(xArg, yArg){
		return getTouchState(Qt.point(xArg, yArg)) !== touchNone
	}

	function isInsideBoundingBox(xArg, yArg){
		return isInside(xArg, yArg)
	}

	function getBoundingBoxPoints(){
		return {
			"topLeftPoint": center,
			"topRightPoint": center,
			"bottomRightPoint": center,
			"bottomLeftPoint": center
		}
	}

	function getBoundingBoxCoordinate(){
		return getBoundingBoxPoints().topLeftPoint
	}

	function getBoundingBoxWidth(){
		let box = getBoundingBoxPoints()

		return box.bottomRightPoint.x - box.topLeftPoint.x
	}

	function getBoundingBoxHeight(){
		let box = getBoundingBoxPoints()

		return box.bottomRightPoint.y - box.topLeftPoint.y
	}

	function getBoundingBoxCornerPoints(isScreenPosition){
		let pointsObj = getBoundingBoxPoints()
		if(!isScreenPosition){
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
		let screenPosition = getScreenPosition(center)
		beginLogDrag(center)
		setLogDragPosition(getLogPosition(Qt.point(screenPosition.x + deltaX, screenPosition.y + deltaY)))
	}
}
