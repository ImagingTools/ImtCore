import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0

import imtcontrols 1.0


/**
	Annulus as iview::CAnnulusShape, with isSegment the annulus segment as iview::CAnnulusSegmentShape.
	Annulus: when selected four tickers on the inner circle (on the axes) and four on the outer circle (on the
	diagonals) change the radii. Segment: two radius tickers in the middle direction and two angle tickers
	(TT_CHECKBOX_ON) on the middle radius at the begin and the end angle. The shape is touched on its lines and dragged
	there; the center is a pin if isCenterVisible.
	The angles are those of i2d::CAnnulusSegment: radians, the segment goes from beginAngle to endAngle.
*/
PinShape {
	id: annulusShape

	property real innerRadius: 0
	property real outerRadius: 0
	property real beginAngle: 0
	property real endAngle: 0
	property bool isSegment: false

	property string color: Style.borderColor
	property string borderColor: color
	property int borderWidth: 1
	property real brashAlpha: 1
	property real penAlpha: 1

	property bool isEditableRadiusInner: true
	property bool isEditableRadiusOuter: true
	property bool isEditableAngles: true
	property bool isCenterVisible: true

	readonly property int annulusEditNone: 0
	readonly property int annulusEditInnerRadius: 1
	readonly property int annulusEditOuterRadius: 2
	readonly property int annulusEditAngle1: 3
	readonly property int annulusEditAngle2: 4
	property int annulusEditMode: annulusEditNone

	// CAnnulusShape::IsEditableRadius
	function isEditableRadius(){
		return isEditableRadiusInner || isEditableRadiusOuter
	}

	function getInnerTickers(){
		return getCircleTickers(innerRadius, 0)
	}

	// On the diagonals (xyShift2 = outerRadius / sqrt(2))
	function getOuterTickers(){
		return getCircleTickers(outerRadius, Math.PI / 4)
	}

	function getPolarPosition(angle, radius){
		return getScreenPosition(Qt.point(center.x + Math.cos(angle) * radius, center.y + Math.sin(angle) * radius))
	}

	// The radius tickers of the segment in the middle direction
	function getSegmentRadiusTickers(){
		let middleAngle = (beginAngle + endAngle) * 0.5

		return [getPolarPosition(middleAngle, innerRadius), getPolarPosition(middleAngle, outerRadius)]
	}

	// The angle tickers of the segment on the middle radius
	function getSegmentAngleTickers(){
		let middleRadius = (outerRadius + innerRadius) * 0.5

		return [getPolarPosition(beginAngle, middleRadius), getPolarPosition(endAngle, middleRadius)]
	}

	function getTouchState(screenPosition){
		return isSegment ? getSegmentTouchState(screenPosition) : getAnnulusTouchState(screenPosition)
	}

	// CAnnulusShape::IsTouched
	function getAnnulusTouchState(screenPosition){
		if(isSelected && isEditableRadius()){
			if(isEditableRadiusInner && isAnyTickerTouched(screenPosition, getInnerTickers(), DesignScheme.tickerNormal)){
				return touchTicker
			}
			if(isEditableRadiusOuter && isAnyTickerTouched(screenPosition, getOuterTickers(), DesignScheme.tickerNormal)){
				return touchTicker
			}
		}

		let localLineWidth = getLocalLineWidth(screenPosition)
		let distance = AnalyticGeometry.distanceBetweenPoints2d(getLogPosition(screenPosition), center)
		if(Math.abs(distance - innerRadius) < localLineWidth || Math.abs(distance - outerRadius) < localLineWidth){
			return isEditablePosition ? touchDraggable : touchInactive
		}

		if(isCenterVisible){
			return getPinTouchState(screenPosition)
		}

		return touchNone
	}

	// CAnnulusSegmentShape::IsTouched: the arcs and the radial sides, within the logical line width on the screen
	function getSegmentTouchState(screenPosition){
		if(isSelected && isEditableRadius() && isAnyTickerTouched(screenPosition, getSegmentRadiusTickers(), DesignScheme.tickerNormal)){
			return touchTicker
		}
		if(isSelected && isEditableAngles && isAnyTickerTouched(screenPosition, getSegmentAngleTickers(), DesignScheme.tickerNormal)){
			return touchTicker
		}

		let viewScale = getViewScale()
		let lineWidth = DesignScheme.logicalLineWidth
		let position = getLogPosition(screenPosition)
		let deltaX = position.x - center.x
		let deltaY = position.y - center.y
		let distance = Math.sqrt(deltaX * deltaX + deltaY * deltaY)
		let middleRadius = (outerRadius - innerRadius) / 2 + innerRadius

		let angle = Math.atan2(deltaY, deltaX)
		if(angle < beginAngle){
			angle += 2 * Math.PI
		}
		if(angle > endAngle){
			angle -= 2 * Math.PI
		}

		if(viewScale * Math.abs(innerRadius - distance) < lineWidth || viewScale * Math.abs(outerRadius - distance) < lineWidth){
			if(angle >= beginAngle && angle <= endAngle){
				return isEditablePosition ? touchDraggable : touchInactive
			}
		}

		if(viewScale * middleRadius * Math.abs(beginAngle - angle) < lineWidth || viewScale * middleRadius * Math.abs(endAngle - angle) < lineWidth){
			if(distance >= innerRadius && distance <= outerRadius){
				return isEditablePosition ? touchDraggable : touchInactive
			}
		}

		if(isCenterVisible){
			return getPinTouchState(screenPosition)
		}

		return touchNone
	}

	// CAnnulusShape::OnMouseButton, CAnnulusSegmentShape::OnMouseButton
	function onTickerMouseButton(screenPosition, isDown, button){
		let tickerType = isSelected ? DesignScheme.tickerNormal : DesignScheme.tickerInactive
		if(isDown && isEditableRadius()){
			if(isSegment){
				let radiusTickers = getSegmentRadiusTickers()
				if(isInsideTicker(screenPosition, radiusTickers[0], tickerType)){
					return beginAnnulusEdit(annulusEditInnerRadius)
				}
				if(isInsideTicker(screenPosition, radiusTickers[1], tickerType)){
					return beginAnnulusEdit(annulusEditOuterRadius)
				}
			}
			else{
				if(isEditableRadiusInner && isAnyTickerTouched(screenPosition, getInnerTickers(), tickerType)){
					return beginAnnulusEdit(annulusEditInnerRadius)
				}
				if(isEditableRadiusOuter && isAnyTickerTouched(screenPosition, getOuterTickers(), tickerType)){
					return beginAnnulusEdit(annulusEditOuterRadius)
				}
			}
		}

		if(isSegment && isDown && isEditableAngles){
			let angleTickers = getSegmentAngleTickers()
			if(isInsideTicker(screenPosition, angleTickers[0], tickerType)){
				return beginAnnulusEdit(annulusEditAngle1)
			}
			if(isInsideTicker(screenPosition, angleTickers[1], tickerType)){
				return beginAnnulusEdit(annulusEditAngle2)
			}
		}

		annulusEditMode = annulusEditNone

		return onPinMouseButton(screenPosition, isDown)
	}

	function beginAnnulusEdit(editMode){
		annulusEditMode = editMode
		beginTickerDrag()

		return true
	}

	// CAnnulusShape::OnMouseMove, CAnnulusSegmentShape::OnMouseMove
	function onTickerMouseMove(screenPosition){
		if(!isTickerDragActive){
			return false
		}

		if(annulusEditMode === annulusEditNone){
			return onPinMouseMove(screenPosition)
		}

		let position = getLogPosition(screenPosition)
		let distance = AnalyticGeometry.distanceBetweenPoints2d(center, position)
		let angle = Math.atan2(position.y - center.y, position.x - center.x)

		switch(annulusEditMode){
		case annulusEditInnerRadius:
			innerRadius = distance
			break
		case annulusEditOuterRadius:
			outerRadius = distance
			break
		case annulusEditAngle1:
			let newEndAngle = endAngle
			if(angle > newEndAngle){
				newEndAngle += 2 * Math.PI
			}
			else if(angle + 2 * Math.PI < newEndAngle){
				newEndAngle -= 2 * Math.PI
			}
			beginAngle = angle
			endAngle = newEndAngle
			break
		case annulusEditAngle2:
			let newBeginAngle = beginAngle
			if(newBeginAngle > angle){
				newBeginAngle -= 2 * Math.PI
			}
			else if(newBeginAngle + 2 * Math.PI < angle){
				newBeginAngle += 2 * Math.PI
			}
			beginAngle = newBeginAngle
			endAngle = angle
			break
		default:
			return false
		}

		updateModelChanges()

		return true
	}

	// The area of the segment: the outer arc from beginAngle to endAngle and the inner arc back, through calibrated points
	function addSegmentPath(ctx){
		let startAngle = beginAngle
		let stopAngle = endAngle
		if(startAngle > stopAngle){
			startAngle -= 2 * Math.PI
		}

		let minRadius = Math.min(innerRadius, outerRadius)
		let maxRadius = Math.max(innerRadius, outerRadius)
		let steps = Math.max(8, Math.ceil(Math.abs(stopAngle - startAngle) / (Math.PI / 64)))

		for(let i = 0; i <= steps; i++){
			let point = getPolarPosition(startAngle + (stopAngle - startAngle) * i / steps, maxRadius)
			if(i === 0){
				ctx.moveTo(point.x, point.y)
			}
			else{
				ctx.lineTo(point.x, point.y)
			}
		}
		for(let i = steps; i >= 0; i--){
			let point = getPolarPosition(startAngle + (stopAngle - startAngle) * i / steps, minRadius)
			ctx.lineTo(point.x, point.y)
		}
		ctx.closePath()
	}

	function draw(ctx, transformMatrixArg){
		if(isCenterVisible){
			drawPin(ctx)
		}

		ctx.save()
		if(lineDashArray.length && !isSelected){
			ctx.setLineDash(lineDashArray)
		}

		ctx.fillStyle = color
		ctx.strokeStyle = borderColor
		ctx.lineWidth = borderWidth
		ctx.fillRule = Qt.OddEvenFill

		ctx.beginPath()
		if(isSegment){
			addSegmentPath(ctx)
		}
		else{
			addBezierCircle(ctx, innerRadius, 0)
			addBezierCircle(ctx, outerRadius, Math.PI / 4)
		}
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

		if(!isSelected){
			return
		}

		if(isSegment){
			// CAnnulusSegmentShape::Draw shows the radius tickers with the flag of the inner radius
			if(isEditableRadiusInner){
				let radiusTickers = getSegmentRadiusTickers()
				drawTicker(ctx, radiusTickers[0], DesignScheme.tickerNormal)
				drawTicker(ctx, radiusTickers[1], DesignScheme.tickerNormal)
			}
			if(isEditableAngles){
				let angleTickers = getSegmentAngleTickers()
				drawTicker(ctx, angleTickers[0], DesignScheme.tickerCheckboxOn)
				drawTicker(ctx, angleTickers[1], DesignScheme.tickerCheckboxOn)
			}

			return
		}

		if(isEditableRadiusInner){
			let innerTickers = getInnerTickers()
			for(let i = 0; i < innerTickers.length; i++){
				drawTicker(ctx, innerTickers[i], DesignScheme.tickerNormal)
			}
		}
		if(isEditableRadiusOuter){
			let outerTickers = getOuterTickers()
			for(let i = 0; i < outerTickers.length; i++){
				drawTicker(ctx, outerTickers[i], DesignScheme.tickerNormal)
			}
		}
	}

	// Older view interface

	function getBoundingBoxPoints(){
		let radius = Math.max(innerRadius, outerRadius)

		return {
			"topLeftPoint": Qt.point(center.x - radius, center.y - radius),
			"topRightPoint": Qt.point(center.x + radius, center.y - radius),
			"bottomRightPoint": Qt.point(center.x + radius, center.y + radius),
			"bottomLeftPoint": Qt.point(center.x - radius, center.y + radius)
		}
	}
}
