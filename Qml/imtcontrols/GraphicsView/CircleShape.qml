import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0

import imtcontrols 1.0


/**
	Circle as iview::CCircleShape: when selected four radius tickers (TT_NORMAL) on the axes change the radius;
	the circle is touched on its line (within the local line width) and dragged there; the center is a pin
	(CPinShape) if isCenterVisible. The line is drawn as four cubic curves through calibrated points.
*/
PinShape {
	id: circleShape

	property real radius: Style.sizeHintBXS
	property string color: Style.borderColor
	property string borderColor: color
	property int borderWidth: 1
	property real opacity: brashAlpha
	property real brashAlpha: 1
	property real penAlpha: 1

	property bool isEditableRadius: true
	property bool isCenterVisible: true

	// i2d::COrientedCircle (iview::COrientedCircleShape): eight orientation markers on the circle
	property bool isOrientationVisible: false
	property bool isOrientedOutside: true

	readonly property int circleEditNone: 0
	readonly property int circleEditRadius: 1
	property int circleEditMode: circleEditNone

	function getRadiusTickers(){
		return getCircleTickers(radius, 0)
	}

	// CCircleShape::IsTouched
	function getTouchState(screenPosition){
		if(isEditableRadius && isSelected && isAnyTickerTouched(screenPosition, getRadiusTickers(), DesignScheme.tickerNormal)){
			return touchTicker
		}

		let localLineWidth = getLocalLineWidth(screenPosition)
		let position = getLogPosition(screenPosition)
		if(Math.abs(AnalyticGeometry.distanceBetweenPoints2d(position, center) - radius) < localLineWidth){
			return isEditablePosition ? touchDraggable : touchInactive
		}

		if(isCenterVisible){
			return getPinTouchState(screenPosition)
		}

		return touchNone
	}

	// CCircleShape::OnMouseButton
	function onTickerMouseButton(screenPosition, isDown, button){
		if(isDown && isEditableRadius){
			let tickerType = isSelected ? DesignScheme.tickerNormal : DesignScheme.tickerInactive
			if(isAnyTickerTouched(screenPosition, getRadiusTickers(), tickerType)){
				circleEditMode = circleEditRadius
				beginTickerDrag()

				return true
			}
		}

		circleEditMode = circleEditNone
		if(isCenterVisible){
			return onPinMouseButton(screenPosition, isDown)
		}

		endTickerDrag()

		return false
	}

	// CCircleShape::OnMouseMove
	function onTickerMouseMove(screenPosition){
		if(!isTickerDragActive){
			return false
		}

		if(circleEditMode === circleEditRadius){
			let newRadius = AnalyticGeometry.distanceBetweenPoints2d(center, getLogPosition(screenPosition))
			if(newRadius !== radius){
				radius = newRadius
				updateModelChanges()
			}

			return true
		}

		return isCenterVisible ? onPinMouseMove(screenPosition) : false
	}

	// COrientedCircleShape::Draw: the markers on eight arcs, the dark side outside if isOrientedOutside
	function drawOrientationMarkers(ctx){
		let nodesCount = 8
		let viewScale = getViewScale()
		for(let i = 0; i < nodesCount; i++){
			let angle = (i + 0.5) * 2 * Math.PI / nodesCount
			let vectorX = Math.cos(angle) * radius
			let vectorY = Math.sin(angle) * radius
			let factor = (isOrientedOutside ? 1 : -1) * Math.PI / nodesCount
			let tangentX = vectorY * factor // orthogonal (y, -x)
			let tangentY = -vectorX * factor
			let segmentCenterX = center.x + vectorX
			let segmentCenterY = center.y + vectorY
			drawOrientationMarker(ctx,
						getScreenPosition(Qt.point(segmentCenterX - tangentX, segmentCenterY - tangentY)),
						getScreenPosition(Qt.point(segmentCenterX + tangentX, segmentCenterY + tangentY)),
						viewScale)
		}
	}

	function draw(ctx, transformMatrixArg){
		if(isOrientationVisible){
			drawOrientationMarkers(ctx)
		}

		if(isCenterVisible){
			drawPin(ctx)
		}

		ctx.save()
		if(lineDashArray.length && !isSelected){
			ctx.setLineDash(lineDashArray)
		}

		ctx.fillStyle = getFillStyle(ctx, transformMatrixArg)
		ctx.strokeStyle = borderColor
		ctx.lineWidth = borderWidth

		ctx.beginPath()
		addBezierCircle(ctx, radius, 0)
		ctx.globalAlpha = brashAlpha
		ctx.fill()
		ctx.globalAlpha = penAlpha
		ctx.stroke()
		ctx.globalAlpha = 1

		if(isSelected){
			ctx.setLineDash([])
			ctx.strokeStyle = DesignScheme.selectionColor
			ctx.lineWidth = DesignScheme.selectionLineWidth
			ctx.stroke()
		}
		ctx.restore()

		if(isEditableRadius && isSelected){
			let tickers = getRadiusTickers()
			for(let i = 0; i < tickers.length; i++){
				drawTicker(ctx, tickers[i], DesignScheme.tickerNormal)
			}
		}
	}

	function getFillStyle(ctx, transformMatrixArg){
		return color
	}

	// Older view interface

	function getBoundingBoxPoints(){
		return {
			"topLeftPoint": Qt.point(center.x - radius, center.y - radius),
			"topRightPoint": Qt.point(center.x + radius, center.y - radius),
			"bottomRightPoint": Qt.point(center.x + radius, center.y + radius),
			"bottomLeftPoint": Qt.point(center.x - radius, center.y + radius)
		}
	}
}
