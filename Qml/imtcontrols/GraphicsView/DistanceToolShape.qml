import QtQuick 2.12

import imtcontrols 1.0


/**
	The distance measuring tool of the view as iview::CDistanceToolShape. It is in the tools layer while
	GraphicsView.isDistanceMeasureToolActive is set and gets the mouse before the shapes:
	a click sets the start point, the end point follows the mouse, a second click sets it; afterwards the end points can
	be dragged at their tickers. Any other button resets the tool. The label shows the length in the units of the display
	calibration (ACF always writes "mm" then), in pixels without one.
	The points are view coordinates (the logical coordinates of a shape without calibration).
*/
GraphicsShapeBase {
	id: distanceTool

	property var point1: null
	property var point2: null

	readonly property int measureNone: 0
	readonly property int measureStart: 1
	readonly property int measureDone: 2
	property int measureState: measureNone

	property int dragNodeIndex: -1
	property var pressScreenPosition: Qt.point(0, 0)

	// The view focuses the tool between the clicks (CDistanceToolShape::BeginDrag: OnShapeFocused)
	property bool isFocused: false

	isEditable: false

	function reset(){
		measureState = measureNone
		dragNodeIndex = -1
		point1 = null
		point2 = null
		isFocused = false
	}

	// CDistanceToolShape::IsTouched
	function getTouchState(screenPosition){
		if(!point1 || !point2){
			return touchNone
		}

		if(isInsideTicker(screenPosition, getScreenPosition(point1), DesignScheme.tickerMove)
					|| isInsideTicker(screenPosition, getScreenPosition(point2), DesignScheme.tickerMove)){
			return touchTicker
		}

		return touchNone
	}

	// CDistanceToolShape::OnMouseButton; true if the tool took the event
	function onToolMouseButton(screenPosition, isDown, button){
		dragNodeIndex = -1

		if(button !== Qt.LeftButton){
			reset()

			return false
		}

		if(isDown){
			if(measureState === measureDone){
				if(isInsideTicker(screenPosition, getScreenPosition(point1), DesignScheme.tickerMove)){
					dragNodeIndex = 0
				}
				if(isInsideTicker(screenPosition, getScreenPosition(point2), DesignScheme.tickerMove)){
					dragNodeIndex = 1
				}
				if(dragNodeIndex > -1){
					isFocused = true

					return true
				}
			}

			if(measureState !== measureStart){
				pressScreenPosition = screenPosition
			}
			isFocused = true

			// between the clicks the tool has the focus, so nothing below gets the press
			return measureState === measureStart
		}

		if(isInsideTicker(screenPosition, pressScreenPosition, DesignScheme.tickerMove)){
			if(measureState !== measureStart){
				let beginPosition = getLogPosition(pressScreenPosition)
				point1 = beginPosition
				point2 = beginPosition
				measureState = measureStart

				return true
			}

			point2 = getLogPosition(screenPosition)
			measureState = measureDone
			isFocused = false

			return true
		}

		if(measureState !== measureStart){
			isFocused = false
		}

		return false
	}

	// CDistanceToolShape::OnMouseMove (with or without a button); true if the tool took the event
	function onToolMouseMove(screenPosition){
		if(dragNodeIndex > -1){
			if(dragNodeIndex === 0){
				point1 = getLogPosition(screenPosition)
			}
			else{
				point2 = getLogPosition(screenPosition)
			}

			return true
		}

		if(measureState !== measureStart){
			return false
		}

		pressScreenPosition = screenPosition
		point2 = getLogPosition(screenPosition)

		return true
	}

	// The length in the units of the display calibration (CDistanceToolShape::DrawLabel)
	function getLengthText(){
		let view = viewItem
		let calibration = view && view.displayCalibration ? view.displayCalibration : null
		let length = Math.sqrt((point2.x - point1.x) * (point2.x - point1.x) + (point2.y - point1.y) * (point2.y - point1.y))
		if(calibration){
			let position1 = calibration.getInvPositionAt(point1)
			let position2 = calibration.getInvPositionAt(point2)
			if(position1 && position2){
				length = Math.sqrt((position2.x - position1.x) * (position2.x - position1.x) + (position2.y - position1.y) * (position2.y - position1.y))
				length *= Math.abs(view.getUnitFactor())
			}

			return length.toFixed(1) + " " + view.getUnitName()
		}

		return length.toFixed(1) + " px"
	}

	function drawLabel(ctx, screenPoint1, screenPoint2){
		let text = getLengthText()
		let fontSize = 11 // 8 pt
		let paddings = 5
		ctx.save()
		ctx.font = "bold " + fontSize + "px Arial"
		let textWidth = ctx.measureText(text).width
		let textHeight = fontSize * 1.3
		let textX = screenPoint2.x - screenPoint1.x > 0 ? screenPoint2.x + 15 + paddings : screenPoint2.x - 15 - paddings - textWidth
		let textY = screenPoint2.y - 0.5 * textHeight

		let left = textX - paddings
		let top = textY - paddings
		let width = textWidth + 2 * paddings
		let height = textHeight + 2 * paddings
		let radius = 5
		ctx.beginPath()
		ctx.moveTo(left + radius, top)
		ctx.lineTo(left + width - radius, top)
		ctx.arcTo(left + width, top, left + width, top + radius, radius)
		ctx.lineTo(left + width, top + height - radius)
		ctx.arcTo(left + width, top + height, left + width - radius, top + height, radius)
		ctx.lineTo(left + radius, top + height)
		ctx.arcTo(left, top + height, left, top + height - radius, radius)
		ctx.lineTo(left, top + radius)
		ctx.arcTo(left, top, left + radius, top, radius)
		ctx.closePath()
		ctx.fillStyle = "rgba(32,32,32,0.59)"
		ctx.strokeStyle = "#141414"
		ctx.lineWidth = 1
		ctx.fill()
		ctx.stroke()

		ctx.fillStyle = "lightgray"
		ctx.textBaseline = "top"
		ctx.fillText(text, textX, textY)
		ctx.restore()
	}

	// CDistanceToolShape::Draw: end marks and the line in parts of 10 pixels, black and light gray
	function draw(ctx, transformMatrixArg){
		if(!point1 || !point2 || measureState === measureNone){
			return
		}

		let screenPoint1 = getScreenPosition(point1)
		let screenPoint2 = getScreenPosition(point2)
		let deltaX = screenPoint2.x - screenPoint1.x
		let deltaY = screenPoint2.y - screenPoint1.y
		let screenLength = Math.sqrt(deltaX * deltaX + deltaY * deltaY)

		ctx.save()
		if(screenLength > 1e-9){
			let dirX = deltaX / screenLength
			let dirY = deltaY / screenLength
			let ortX = dirY // orthogonal (y, -x)
			let ortY = -dirX
			let tickerSize = 10
			ctx.strokeStyle = DesignScheme.tickerPenColor
			ctx.lineWidth = 1
			ctx.beginPath()
			ctx.moveTo(screenPoint1.x, screenPoint1.y)
			ctx.lineTo(screenPoint1.x - dirX * tickerSize, screenPoint1.y - dirY * tickerSize)
			ctx.moveTo(screenPoint1.x - ortX * tickerSize, screenPoint1.y - ortY * tickerSize)
			ctx.lineTo(screenPoint1.x + ortX * tickerSize, screenPoint1.y + ortY * tickerSize)
			ctx.moveTo(screenPoint2.x, screenPoint2.y)
			ctx.lineTo(screenPoint2.x + dirX * tickerSize, screenPoint2.y + dirY * tickerSize)
			ctx.moveTo(screenPoint2.x - ortX * tickerSize, screenPoint2.y - ortY * tickerSize)
			ctx.lineTo(screenPoint2.x + ortX * tickerSize, screenPoint2.y + ortY * tickerSize)
			ctx.stroke()

			let partLength = 10
			let alphaStep = partLength / screenLength
			let previous = point1
			let index = 0
			ctx.lineWidth = 3
			for(let alpha = alphaStep; alpha < 1; alpha += alphaStep, index++){
				let position = Qt.point(point1.x + (point2.x - point1.x) * alpha, point1.y + (point2.y - point1.y) * alpha)
				let from = getScreenPosition(previous)
				let to = getScreenPosition(position)
				ctx.strokeStyle = index % 2 ? "lightgray" : "black"
				ctx.beginPath()
				ctx.moveTo(from.x, from.y)
				ctx.lineTo(to.x, to.y)
				ctx.stroke()
				previous = position
			}
			let from = getScreenPosition(previous)
			ctx.strokeStyle = index % 2 ? "lightgray" : "black"
			ctx.beginPath()
			ctx.moveTo(from.x, from.y)
			ctx.lineTo(screenPoint2.x, screenPoint2.y)
			ctx.stroke()
		}
		ctx.restore()

		drawLabel(ctx, screenPoint1, screenPoint2)
	}
}
