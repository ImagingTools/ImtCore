import QtQuick 2.12

import imtcontrols 1.0


/**
	A polyline with a tube as iview::CTubePolylineShape (i2d::CTubePolyline): every node has a tube range
	{min, max} (i2d::CTubeNode, default -10..10); the left border is at node - knee * min, the right one at
	node - knee * max. In the move mode the borders have move tickers: dragging one changes its side of the range,
	with Ctrl both sides symmetrically. An inserted node gets the range between its neighbours.
*/
PolygonShape {
	id: tubePolylineShape

	isPolyline: true
	isClosed: false

	property var tubeRanges: [] // [{"min": -10, "max": 10}] per node

	readonly property int tubeEditNone: 0
	readonly property int tubeEditBasic: 1
	readonly property int tubeEditLeft: 2
	readonly property int tubeEditRight: 3
	property int tubeEditMode: tubeEditNone
	property int editedNodeIndex: -1

	function getTubeRange(index){
		let range = tubeRanges[index]

		return range ? range : {"min": -10, "max": 10}
	}

	function setTubeRange(index, range){
		let newRanges = getCompleteTubeRanges()
		newRanges[index] = {"min": range.min, "max": range.max}
		tubeRanges = newRanges
	}

	function getCompleteTubeRanges(){
		let result = []
		for(let i = 0; i < points.length; i++){
			let range = getTubeRange(i)
			result.push({"min": range.min, "max": range.max})
		}

		return result
	}

	// i2d::CPolyline::GetKneeVector
	function getKneeVector(index){
		let nodesCount = points.length
		if(nodesCount <= 1){
			return Qt.point(0, 0)
		}

		if(!isClosed){
			if(index === 0){
				return getNormalized(getOrthogonal(subVectors(points[1], points[0])))
			}
			if(index === nodesCount - 1){
				return getNormalized(getOrthogonal(subVectors(points[index], points[index - 1])))
			}
		}

		let prevPoint = points[(index + nodesCount - 1) % nodesCount]
		let point = points[index]
		let nextPoint = points[(index + 1) % nodesCount]
		let prevNormal = getNormalized(getOrthogonal(subVectors(point, prevPoint)))
		let nextNormal = getNormalized(getOrthogonal(subVectors(nextPoint, point)))
		let factor = prevNormal.x * nextNormal.x + prevNormal.y * nextNormal.y + 1
		if(factor > 1e-8){
			return Qt.point((prevNormal.x + nextNormal.x) / factor, (prevNormal.y + nextNormal.y) / factor)
		}

		return Qt.point(1, 0)
	}

	function getLeftPosition(index){
		let knee = getKneeVector(index)
		let range = getTubeRange(index)

		return Qt.point(points[index].x - knee.x * range.min, points[index].y - knee.y * range.min)
	}

	function getRightPosition(index){
		let knee = getKneeVector(index)
		let range = getTubeRange(index)

		return Qt.point(points[index].x - knee.x * range.max, points[index].y - knee.y * range.max)
	}

	// TDataNodePolyline::InsertNode, RemoveNode: the node data go with the nodes
	function insertNode(index, position){
		let newRanges = getCompleteTubeRanges()
		newRanges.splice(index, 0, {"min": -10, "max": 10})
		let newPoints = points.slice()
		newPoints.splice(index, 0, position)
		tubeRanges = newRanges
		points = newPoints
	}

	function removeNode(index){
		let newRanges = getCompleteTubeRanges()
		newRanges.splice(index, 1)
		let newPoints = points.slice()
		newPoints.splice(index, 1)
		tubeRanges = newRanges
		points = newPoints
	}

	function openAtNode(index){
		if(index > 0){
			let ranges = getCompleteTubeRanges()
			tubeRanges = ranges.slice(index).concat(ranges.slice(0, index))
			points = points.slice(index).concat(points.slice(0, index))
		}
		isClosed = false
	}

	// borderIndex 0: the node, 1: the left border, 2: the right border
	function getBorderPosition(borderIndex, index){
		if(borderIndex === 1){
			return getLeftPosition(index)
		}

		if(borderIndex === 2){
			return getRightPosition(index)
		}

		return points[index]
	}

	function getCastPoints(){
		let result = []
		for(let i = 0; i < points.length; i++){
			result.push(points[i])
			result.push(getLeftPosition(i))
			result.push(getRightPosition(i))
		}

		return result
	}

	// CTubePolylineShape::IsCurveTouched: the middle line and both borders on the screen
	function isCurveTouched(screenPosition){
		let nodesCount = points.length
		if(nodesCount < 2){
			return false
		}

		for(let borderIndex = 0; borderIndex < 3; borderIndex++){
			for(let i = 1; i < nodesCount; i++){
				let point1 = getScreenPosition(getBorderPosition(borderIndex, i - 1))
				let point2 = getScreenPosition(getBorderPosition(borderIndex, i))
				if(AnalyticGeometry.distanceBetweenPointAndSegment2d(screenPosition, point1, point2) < DesignScheme.logicalLineWidth){
					return true
				}
			}
		}

		return false
	}

	// The border ticker at the screen position, the last node first (CTubePolylineShape::OnMouseButton, IsTouched)
	function findBorderTicker(screenPosition){
		for(let i = points.length - 1; i >= 0; --i){
			if(isInsideTicker(screenPosition, getScreenPosition(getRightPosition(i)), DesignScheme.tickerMove)){
				return {"index": i, "mode": tubeEditRight}
			}
			if(isInsideTicker(screenPosition, getScreenPosition(getLeftPosition(i)), DesignScheme.tickerMove)){
				return {"index": i, "mode": tubeEditLeft}
			}
		}

		return null
	}

	function getTouchState(screenPosition){
		let touchState = getPolygonTouchState(screenPosition)
		if(touchState !== touchNone){
			return touchState
		}

		if(getEditMode() !== editModeMove){
			return touchNone
		}

		return findBorderTicker(screenPosition) ? touchTicker : touchNone
	}

	function onTickerMouseButton(screenPosition, isDown, button){
		tubeEditMode = tubeEditNone
		let editMode = getEditMode()
		if(editMode === editModeMove){
			let found = findBorderTicker(screenPosition)
			if(found){
				tubeEditMode = found.mode
				editedNodeIndex = found.index
				if(isDown){
					beginTickerDrag()

					return true
				}

				endTickerDrag()

				return false
			}
		}

		if(onPolygonMouseButton(screenPosition, isDown, button)){
			tubeEditMode = tubeEditBasic
			if(editMode === editModeAdd && points.length > 2){
				// the inserted node gets the range between its neighbours (TRange::SetInterpolated with 0.5)
				let index = referenceIndex
				let nodesCount = points.length
				let leftRange = getTubeRange(index > 0 ? index - 1 : index + 1)
				let rightRange = getTubeRange(index < nodesCount - 1 ? index + 1 : index - 1)
				setTubeRange(index, {"min": (leftRange.min + rightRange.min) * 0.5, "max": (leftRange.max + rightRange.max) * 0.5})
				updateModelChanges()
			}

			return true
		}

		endTickerDrag()

		return false
	}

	function onTickerMouseMove(screenPosition){
		if(getEditMode() === editModeMove && (tubeEditMode === tubeEditLeft || tubeEditMode === tubeEditRight)){
			let index = editedNodeIndex
			let knee = getKneeVector(index)
			let kneeLength2 = knee.x * knee.x + knee.y * knee.y
			if(kneeLength2 <= 0){
				return false
			}

			let position = getLogPosition(screenPosition)
			let delta = subVectors(position, points[index])
			let newWidth = Math.abs((knee.x * delta.x + knee.y * delta.y) / kneeLength2)
			let range = getTubeRange(index)
			let newRange = {"min": range.min, "max": range.max}
			if((getKeysState() & Qt.ControlModifier) !== 0){
				newRange.min = -newWidth
				newRange.max = newWidth
			}
			else if(tubeEditMode === tubeEditLeft){
				newRange.min = -newWidth
			}
			else{
				newRange.max = newWidth
			}
			setTubeRange(index, newRange)
			updateModelChanges()

			return true
		}

		if(tubeEditMode === tubeEditNone){
			return true
		}

		return onPolygonMouseMove(screenPosition)
	}

	// CTubePolylineShape::DrawCurve: the middle line, the borders dashed, the direction arrows if isOrientationVisible
	function drawCurve(ctx, params_){
		let nodesCount = points.length
		if(nodesCount < 2){
			return
		}

		let lineColor = isSelected ? DesignScheme.selectionColor : (params_.color !== undefined ? params_.color : color)
		let width = isSelected ? DesignScheme.selectionLineWidth : (params_.lineWidth !== undefined ? params_.lineWidth : lineWidth)

		ctx.save()
		ctx.strokeStyle = lineColor
		ctx.lineWidth = width
		ctx.globalAlpha = isSelected ? 1 : penAlpha
		addPath(ctx, false)
		ctx.stroke()

		ctx.setLineDash([4, 4])
		for(let borderIndex = 1; borderIndex <= 2; borderIndex++){
			ctx.beginPath()
			for(let i = 0; i < nodesCount; i++){
				let point = getScreenPosition(getBorderPosition(borderIndex, i))
				if(i === 0){
					ctx.moveTo(point.x, point.y)
				}
				else{
					ctx.lineTo(point.x, point.y)
				}
			}
			ctx.stroke()
		}

		if(isOrientationVisible){
			ctx.beginPath()
			for(let i = 1; i < nodesCount; i++){
				let nodePosition = points[i]
				let centerPos = points[i - 1]
				let direction = subVectors(nodePosition, centerPos)
				if(getLength(direction) > 1e-8){
					let left = getLeftPosition(i)
					let right = getRightPosition(i)
					let arrowWidth = Math.min(getLength(subVectors(left, nodePosition)), getLength(subVectors(right, nodePosition))) * 0.5
					let delta = scaleVector(getNormalized(direction), arrowWidth)
					let orthogonal = getOrthogonal(delta)
					let arrowBegin = getScreenPosition(nodePosition)
					let arrowLeft = getScreenPosition(addVectors(subVectors(nodePosition, delta), orthogonal))
					let arrowRight = getScreenPosition(subVectors(subVectors(nodePosition, delta), orthogonal))
					ctx.moveTo(arrowBegin.x, arrowBegin.y)
					ctx.lineTo(arrowLeft.x, arrowLeft.y)
					ctx.moveTo(arrowBegin.x, arrowBegin.y)
					ctx.lineTo(arrowRight.x, arrowRight.y)
				}
			}
			ctx.stroke()
		}
		ctx.restore()
	}

	// CTubePolylineShape::DrawSelectionElements
	function drawSelectionElements(ctx){
		drawPolygonSelectionElements(ctx)
		if(getEditMode() !== editModeMove){
			return
		}

		let nodesCount = points.length
		for(let i = 0; i < nodesCount; i++){
			drawTicker(ctx, getScreenPosition(getLeftPosition(i)), DesignScheme.tickerMove)
			drawTicker(ctx, getScreenPosition(getRightPosition(i)), DesignScheme.tickerMove)
			if(i > 0 && i < nodesCount - 1){
				drawTicker(ctx, getScreenPosition(points[i]), DesignScheme.tickerCheckboxOn)
			}
		}
	}
}
