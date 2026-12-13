import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0

import imtcontrols 1.0


/**
	Polygon as iview::CPolygonShape, with isPolyline as iview::CPolylineShape (open, or closed with isClosed).
	Editing depends on the edit mode of the view (iview::ISelectable::EditMode):
	- none: the selected shape is moved, scaled and rotated with the frame of RectControlledShapeBase;
	- move: the nodes are moved with their tickers;
	- add: a ticker in the middle of each segment (and at the ends of an open polyline) inserts a node and drags it;
	- remove: a click on a node removes it; on a polyline a right click opens it at the node.
	The shape is touched on its segments (within the logical line width on the screen) and dragged there
	only in the edit mode none or if isAlwaysMovable.
*/
RectControlledShapeBase {
	id: polygonShape

	property string color: "transparent"
	property string borderColor: "transparent"
	property real brashAlpha: 1
	property real penAlpha: 1
	property real lineWidth: 1

	property bool isPolyline: false
	property bool isClosed: !isPolyline
	property bool isEditableNodes: true
	property bool isFirstVisible: false // the first node is marked if not selected
	property bool isAlwaysMovable: false
	property bool isAreaTouchAllowed: false
	property bool isOrientationVisible: false // polyline: the left and the right side of each segment are marked

	// The direction of the frame; it turns with the rotation tickers (CPolygonShape::m_castAxis)
	property var castAxis: Qt.point(1, 0)
	property int referenceIndex: 0
	property var references: []

	function getNodesCount(){
		return points.length
	}

	function isClosedCurve(){
		return isPolyline ? isClosed : true
	}

	// The number of segments (i2d::CPolyline::GetSegmentsCount)
	function getSegmentsCount(){
		let nodesCount = points.length
		if(nodesCount < 2){
			return 0
		}

		return isClosedCurve() ? nodesCount : nodesCount - 1
	}

	// CPolygonShape::GetSegmentMiddle: the segment from the node to the next one, the last one to the first node
	function getSegmentMiddle(index){
		if(points.length < 1){
			return Qt.point(0, 0)
		}

		let next = index + 1 === points.length ? 0 : index + 1

		return Qt.point((points[index].x + points[next].x) / 2, (points[index].y + points[next].y) / 2)
	}

	function setNodePos(index, position){
		let newPoints = points.slice()
		newPoints[index] = position
		points = newPoints
	}

	function insertNode(index, position){
		let newPoints = points.slice()
		newPoints.splice(index, 0, position)
		points = newPoints
	}

	function removeNode(index){
		let newPoints = points.slice()
		newPoints.splice(index, 1)
		points = newPoints
	}

	function containsPosition(position){
		return points.length > 2 && AnalyticGeometry.pointInPolygon(position, points)
	}

	// RectControlledShapeBase

	// The bounding rectangle of the nodes along castAxis (CPolygonShape::EnsureValidNodes)
	function getParallTransform(){
		if(points.length < 1){
			return null
		}

		let axisX = getNormalized(castAxis)
		let axisY = getOrthogonal(axisX)
		let minX = 0
		let minY = 0
		let maxX = 0
		let maxY = 0
		for(let i = 0; i < points.length; i++){
			let castX = axisX.x * points[i].x + axisX.y * points[i].y
			let castY = axisY.x * points[i].x + axisY.y * points[i].y
			if(i === 0 || castX < minX){
				minX = castX
			}
			if(i === 0 || castX > maxX){
				maxX = castX
			}
			if(i === 0 || castY < minY){
				minY = castY
			}
			if(i === 0 || castY > maxY){
				maxY = castY
			}
		}

		return createTransform(scaleVector(axisX, maxX - minX), scaleVector(axisY, maxY - minY),
							   addVectors(scaleVector(axisX, minX), axisY, minY))
	}

	// CPolygonShape::IsCurveTouched, CPolylineShape::IsCurveTouched: a segment on the screen within the logical line width
	function isCurveTouched(screenPosition){
		let nodesCount = points.length
		if(nodesCount < 2){
			return false
		}

		let lineWidth = DesignScheme.logicalLineWidth
		let first = isClosedCurve() ? nodesCount - 1 : 0
		let previous = getScreenPosition(points[first])
		for(let i = isClosedCurve() ? 0 : 1; i < nodesCount; i++){
			let current = getScreenPosition(points[i])
			if(AnalyticGeometry.distanceBetweenPointAndSegment2d(screenPosition, previous, current) < lineWidth){
				return true
			}
			previous = current
		}

		return false
	}

	function isNodeTickerTouched(screenPosition, tickerType){
		for(let i = 0; i < points.length; i++){
			if(isInsideTicker(screenPosition, getScreenPosition(points[i]), tickerType)){
				return true
			}
		}

		return false
	}

	// Ticker interface

	function getTouchState(screenPosition){
		let nodesCount = points.length
		let editMode = getEditMode()

		switch(editMode){
		case editModeNone:
			if(isEditablePosition && isSelected){
				if(isTickerTouched(screenPosition)){
					return touchTicker
				}

				let parallTransform = getParallTransform()
				if(parallTransform && isParallTouched(parallTransform, screenPosition)){
					return touchDraggable
				}
			}
			break

		case editModeMove:
			if(isEditablePosition){
				let moveType = (isSelected || isPolyline) ? DesignScheme.tickerMove : DesignScheme.tickerInactive
				if(isNodeTickerTouched(screenPosition, moveType)){
					return touchTicker
				}
			}
			break

		case editModeRemove:
			if(isPolyline || isEditableNodes){
				let deleteType = (isSelected || isPolyline) ? DesignScheme.tickerDelete : DesignScheme.tickerInactive
				if(isNodeTickerTouched(screenPosition, deleteType)){
					return touchTicker
				}
			}
			break

		case editModeAdd:
			if(isPolyline){
				let inactiveType = DesignScheme.tickerInactive
				let lastIndex = nodesCount - 1
				if(!isClosed && nodesCount > 0){
					lastIndex = nodesCount - 2
					if(isInsideTicker(screenPosition, getScreenPosition(points[0]), inactiveType)
								|| isInsideTicker(screenPosition, getScreenPosition(points[nodesCount - 1]), inactiveType)){
						return touchTicker
					}
				}
				for(let i = 0; i <= lastIndex; i++){
					let next = points[(i + 1) % nodesCount]
					let middle = Qt.point((points[i].x + next.x) * 0.5, (points[i].y + next.y) * 0.5)
					if(isInsideTicker(screenPosition, getScreenPosition(middle), inactiveType)){
						return touchTicker
					}
				}
			}
			else if(isEditableNodes){
				let insertType = isSelected ? DesignScheme.tickerInsert : DesignScheme.tickerInactive
				for(let i = 0; i < nodesCount; i++){
					if(isInsideTicker(screenPosition, getScreenPosition(getSegmentMiddle(i)), insertType)){
						return touchTicker
					}
				}
			}
			break
		}

		if(isCurveTouched(screenPosition)){
			if(isAlwaysMovable || editMode === editModeNone){
				return isEditablePosition ? touchDraggable : touchInactive
			}

			return touchInactive
		}

		if(isAreaTouchAllowed && containsPosition(getLogPosition(screenPosition))){
			return touchArea
		}

		return touchNone
	}

	// CPolygonShape::IsDraggable
	function isDraggable(){
		return isEditablePosition && (isAlwaysMovable || getEditMode() === editModeNone)
	}

	// CPolygonShape::OnMouseButton, CPolylineShape::OnMouseButton
	function onTickerMouseButton(screenPosition, isDown, button){
		if(isDown && points.length > 0){
			let nodesCount = points.length
			let logPosition = getLogPosition(screenPosition)

			switch(getEditMode()){
			case editModeNone:
				if(isSelected && isEditablePosition && onFrameMouseButton(screenPosition, isDown)){
					return true
				}
				break

			case editModeMove:
				if(isEditablePosition){
					for(let i = nodesCount - 1; i >= 0; --i){
						if(isInsideTicker(screenPosition, getScreenPosition(points[i]), DesignScheme.tickerMove)){
							referencePosition = Qt.point(points[i].x - logPosition.x, points[i].y - logPosition.y)
							referenceIndex = i
							beginTickerDrag()

							return true
						}
					}
				}
				break

			case editModeAdd:
				if(isPolyline || isEditableNodes){
					if(insertNodeAt(screenPosition, logPosition)){
						return true
					}
				}
				break

			case editModeRemove:
				if((isPolyline && nodesCount > 2) || (!isPolyline && isEditableNodes)){
					for(let i = nodesCount - 1; i >= 0; --i){
						if(isInsideTicker(screenPosition, getScreenPosition(points[i]), DesignScheme.tickerDelete)){
							beginTickerDrag()

							if(isPolyline && button === Qt.RightButton){
								// Opens the polyline at the node: it becomes the first one
								if(i > 0){
									points = points.slice(i).concat(points.slice(0, i))
								}
								isClosed = false
							}
							else{
								removeNode(i)
							}

							updateModelChanges()
							endTickerDrag()

							return true
						}
					}
				}
				break
			}
		}

		endTickerDrag()

		return false
	}

	// Inserts a node at the insert ticker under the mouse and starts its drag (EM_ADD)
	function insertNodeAt(screenPosition, logPosition){
		let nodesCount = points.length
		let insertType = DesignScheme.tickerInsert

		let lastPoint = (isPolyline && !isClosed) ? points[nodesCount - 1] : getSegmentMiddle(nodesCount - 1)
		if(isInsideTicker(screenPosition, getScreenPosition(lastPoint), insertType)){
			beginInsertedNodeDrag(nodesCount, lastPoint, logPosition)

			return true
		}

		for(let i = nodesCount - 2; i >= 0; --i){
			let middle = getSegmentMiddle(i)
			if(isInsideTicker(screenPosition, getScreenPosition(middle), insertType)){
				beginInsertedNodeDrag(i + 1, middle, logPosition)

				return true
			}
		}

		if(isPolyline && !isClosed){
			let firstPoint = points[0]
			if(isInsideTicker(screenPosition, getScreenPosition(firstPoint), insertType)){
				beginInsertedNodeDrag(0, firstPoint, logPosition)

				return true
			}
		}

		return false
	}

	function beginInsertedNodeDrag(index, position, logPosition){
		beginTickerDrag()
		insertNode(index, position)
		referencePosition = Qt.point(position.x - logPosition.x, position.y - logPosition.y)
		referenceIndex = index
		updateModelChanges()
	}

	// CPolygonShape::OnMouseMove
	function onTickerMouseMove(screenPosition){
		if(!isTickerDragActive){
			return false
		}

		let editMode = getEditMode()
		let logPosition = getLogPosition(screenPosition)
		if(editMode === editModeMove || editMode === editModeAdd){
			setNodePos(referenceIndex, Qt.point(referencePosition.x + logPosition.x, referencePosition.y + logPosition.y))
			updateModelChanges()

			return true
		}

		if(editMode === editModeNone){
			let parallTransform = getParallTransform()
			if(!parallTransform){
				return false
			}

			let moveTransform = calcMoveTransform(logPosition, parallTransform)
			castAxis = applyDeform(moveTransform, castAxis)

			let newPoints = []
			for(let i = 0; i < points.length; i++){
				newPoints.push(applyTransform(moveTransform, points[i]))
			}
			points = newPoints
			updateModelChanges()

			return true
		}

		return false
	}

	function beginLogDrag(logPosition){
		let newReferences = []
		for(let i = 0; i < points.length; i++){
			newReferences.push(Qt.point(points[i].x - logPosition.x, points[i].y - logPosition.y))
		}
		references = newReferences
	}

	function setLogDragPosition(logPosition){
		if(references.length !== points.length){
			beginLogDrag(logPosition)
		}

		let newPoints = []
		for(let i = 0; i < references.length; i++){
			newPoints.push(Qt.point(references[i].x + logPosition.x, references[i].y + logPosition.y))
		}
		points = newPoints
		updateModelChanges()
	}

	// Drawing (CPolygonShape::Draw)

	function draw(ctx, transformMatrixArg){
		let nodesCount = points.length
		if(nodesCount < 1){
			return
		}

		let params_ = getParams()
		if(isPolyline){
			drawCurve(ctx, params_)
		}
		else{
			drawArea(ctx, params_)
		}

		if(isSelected){
			drawSelectionElements(ctx)
		}
		else if(isFirstVisible){
			drawTicker(ctx, getScreenPosition(points[0]), DesignScheme.tickerInactive)
		}
	}

	function addPath(ctx, isClosedPath){
		ctx.beginPath()
		for(let i = 0; i < points.length; i++){
			let point = getScreenPosition(points[i])
			if(i === 0){
				ctx.moveTo(point.x, point.y)
			}
			else{
				ctx.lineTo(point.x, point.y)
			}
		}
		if(isClosedPath){
			ctx.closePath()
		}
	}

	// CPolygonShape::DrawArea: from three nodes
	function drawArea(ctx, params_){
		if(points.length < 3){
			return
		}

		ctx.save()
		ctx.fillStyle = params_.color !== undefined ? params_.color : color
		ctx.strokeStyle = isSelected ? DesignScheme.selectionColor : (params_.borderColor !== undefined ? params_.borderColor : borderColor)
		ctx.lineWidth = isSelected ? DesignScheme.selectionLineWidth : (params_.lineWidth !== undefined ? params_.lineWidth : lineWidth)
		addPath(ctx, true)
		ctx.globalAlpha = brashAlpha
		ctx.fill()
		ctx.globalAlpha = isSelected ? 1 : penAlpha
		ctx.stroke()
		ctx.restore()
	}

	// CPolylineShape::DrawCurve
	function drawCurve(ctx, params_){
		if(points.length < 1){
			return
		}

		if(isOrientationVisible){
			drawOrientationMarkers(ctx)
		}

		ctx.save()
		if(lineDashArray.length && !isSelected){
			ctx.setLineDash(lineDashArray)
		}
		ctx.strokeStyle = isSelected ? DesignScheme.selectionColor : (params_.color !== undefined ? params_.color : color)
		ctx.lineWidth = isSelected ? DesignScheme.selectionLineWidth : (params_.lineWidth !== undefined ? params_.lineWidth : lineWidth)
		ctx.globalAlpha = isSelected ? 1 : penAlpha
		addPath(ctx, isClosed)
		ctx.stroke()
		ctx.restore()
	}

	// CPolylineShape::DrawOrientationMarker for each segment: a dark triangle on the left side, a bright one on the right
	function drawOrientationMarkers(ctx){
		let matrix = getScreenTransform().matrix
		let scale = Math.sqrt(getApproxScale(matrix[0][0], matrix[0][1], matrix[1][0], matrix[1][1]))
		let nodesCount = points.length
		let first = isClosed ? nodesCount - 1 : 0
		let previous = getScreenPosition(points[first])

		ctx.save()
		for(let i = isClosed ? 0 : 1; i < nodesCount; i++){
			let current = getScreenPosition(points[i])
			let delta = subVectors(current, previous)
			let lineLength = getLength(delta)
			if(lineLength >= 1e-6){
				let markerSizeX = 8 * scale
				let markerSizeY = 30 * scale
				let maxMarkerLength = Math.min(20, lineLength * 0.2)
				if(markerSizeY > maxMarkerLength){
					markerSizeX *= maxMarkerLength / markerSizeY
					markerSizeY = maxMarkerLength
				}

				let lineCenter = scaleVector(addVectors(previous, current), 0.5)
				let baseX = scaleVector(getNormalized(delta), markerSizeX)
				let baseY = scaleVector(getNormalized(getOrthogonal(delta)), markerSizeY)
				let point1 = subVectors(lineCenter, baseX)
				let point2 = addVectors(lineCenter, baseX)

				drawTriangle(ctx, point1, point2, subVectors(lineCenter, baseY), "rgba(255,255,255,0.25)", "#000000")
				drawTriangle(ctx, point1, point2, addVectors(lineCenter, baseY), "rgba(0,0,0,0.25)", "#ffffff")
			}
			previous = current
		}
		ctx.restore()
	}

	function drawTriangle(ctx, point1, point2, point3, strokeColor, fillColor){
		ctx.beginPath()
		ctx.moveTo(point1.x, point1.y)
		ctx.lineTo(point2.x, point2.y)
		ctx.lineTo(point3.x, point3.y)
		ctx.closePath()
		ctx.fillStyle = fillColor
		ctx.strokeStyle = strokeColor
		ctx.lineWidth = 1
		ctx.fill()
		ctx.stroke()
	}

	// CPolygonShape::DrawSelectionElements, CPolylineShape::DrawSelectionElements
	function drawSelectionElements(ctx){
		let nodesCount = points.length
		let editMode = getEditMode()

		switch(editMode){
		case editModeNone:
			if(isEditablePosition){
				drawFigure(ctx)
				drawTickers(ctx)
			}
			break

		case editModeMove:
			if(isEditablePosition){
				for(let i = 0; i < nodesCount; i++){
					drawTicker(ctx, getScreenPosition(points[i]), DesignScheme.tickerMove)
				}
			}
			break

		case editModeRemove:
			if(nodesCount > 2){
				for(let i = 0; i < nodesCount; i++){
					drawTicker(ctx, getScreenPosition(points[i]), DesignScheme.tickerDelete)
				}
			}
			break

		case editModeAdd:
			let begin = isPolyline ? 1 : 0
			let end = isPolyline ? nodesCount - 1 : nodesCount
			for(let i = begin; i < end; i++){
				drawTicker(ctx, getScreenPosition(points[i]), DesignScheme.tickerSelectedInactive)
			}

			let isOpened = isPolyline && !isClosed
			if(isOpened){
				drawTicker(ctx, getScreenPosition(points[0]), DesignScheme.tickerInsert)
			}

			let segmentsCount = isPolyline ? getSegmentsCount() : nodesCount
			for(let i = 0; i < segmentsCount; i++){
				drawTicker(ctx, getScreenPosition(getSegmentMiddle(i)), DesignScheme.tickerInsert)
			}

			if(isOpened){
				drawTicker(ctx, getScreenPosition(points[nodesCount - 1]), DesignScheme.tickerInsert)
			}
			break
		}
	}

	// Older view interface

	// CPolygonShape::IsInside: the area of the polygon
	function isInside(xArg, yArg){
		return containsPosition(getLogPosition(Qt.point(xArg, yArg)))
	}

	function isInsideBoundingBox(xArg, yArg){
		return getTouchState(Qt.point(xArg, yArg)) !== touchNone
	}

	function getBoundingBoxPoints(){
		if(!points.length){
			return ({})
		}

		let minX = points[0].x
		let minY = points[0].y
		let maxX = minX
		let maxY = minY
		for(let i = 1; i < points.length; i++){
			minX = Math.min(minX, points[i].x)
			minY = Math.min(minY, points[i].y)
			maxX = Math.max(maxX, points[i].x)
			maxY = Math.max(maxY, points[i].y)
		}

		return {
			"topLeftPoint": Qt.point(minX, minY),
			"topRightPoint": Qt.point(maxX, minY),
			"bottomRightPoint": Qt.point(maxX, maxY),
			"bottomLeftPoint": Qt.point(minX, maxY)
		}
	}

	function getBoundingBoxCoordinate(){
		let box = getBoundingBoxPoints()

		return box.topLeftPoint ? box.topLeftPoint : Qt.point(0, 0)
	}

	function getBoundingBoxWidth(){
		let box = getBoundingBoxPoints()

		return box.topLeftPoint ? box.bottomRightPoint.x - box.topLeftPoint.x : 0
	}

	function getBoundingBoxHeight(){
		let box = getBoundingBoxPoints()

		return box.topLeftPoint ? box.bottomRightPoint.y - box.topLeftPoint.y : 0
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
