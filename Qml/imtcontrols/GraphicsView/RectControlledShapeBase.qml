import QtQuick 2.12

import imtcontrols 1.0


/**
	Base of the shapes that are edited with a frame around them as iview::CRectControlledShapeBase: the frame is a
	parallelogram (the transform from the unit square, getParallTransform()) with tickers at its corners (scale
	proportionally about the opposite corner), at the middles of its sides (scale along one axis) and two rotation
	tickers; the shape is transformed with the frame.
	Affine transforms are {"axisX": point, "axisY": point, "translation": point}: x' = axisX * x + axisY * y + translation
	(i2d::CAffine2d, its deform matrix has the columns axisX and axisY).
*/
GraphicsShapeBase {
	id: rectControlledShape

	property bool isEditableRotation: true
	property bool isEditableWidth: true
	property bool isEditableHeight: true
	property bool isProportionalScaled: false

	hasTickers: true
	canSelect: true // interactive shapes of iview can be selected

	// The nodes of the frame (CRectControlledShapeBase::EditNode)
	readonly property int nodeNode1: 0
	readonly property int nodeNode2: 1
	readonly property int nodeNode3: 2
	readonly property int nodeNode4: 3
	readonly property int nodeCenter: 4
	readonly property int nodeMiddle12: 5
	readonly property int nodeMiddle23: 6
	readonly property int nodeMiddle34: 7
	readonly property int nodeMiddle41: 8
	readonly property int nodeRotation1: 9
	readonly property int nodeRotation2: 10

	// What a ticker drag of the frame does (CRectControlledShapeBase::MouseMode)
	readonly property int mouseModeNone: 0
	readonly property int mouseModeRotation1: 1
	readonly property int mouseModeRotation2: 2
	readonly property int mouseModeWidth1: 3
	readonly property int mouseModeWidth2: 4
	readonly property int mouseModeHeight1: 5
	readonly property int mouseModeHeight2: 6
	readonly property int mouseModeSize1: 7
	readonly property int mouseModeSize2: 8
	readonly property int mouseModeSize3: 9
	readonly property int mouseModeSize4: 10

	property int mouseMode: mouseModeNone
	property var referencePosition: Qt.point(0, 0)

	// Abstract (EnsureValidNodes, IsCurveTouched)

	// The frame of the shape in logical coordinates or null
	function getParallTransform(){
		return null
	}

	function isCurveTouched(screenPosition){
		return false
	}

	// The center of the shape and its move (i2d::IObject2d::GetCenter, MoveCenterTo)
	function getCenter(){
		if(points.length < 1){
			return Qt.point(0, 0)
		}

		let sumX = 0
		let sumY = 0
		for(let i = 0; i < points.length; i++){
			sumX += points[i].x
			sumY += points[i].y
		}

		return Qt.point(sumX / points.length, sumY / points.length)
	}

	function moveCenterTo(position){
		let center = getCenter()
		let deltaX = position.x - center.x
		let deltaY = position.y - center.y
		let newPoints = []
		for(let i = 0; i < points.length; i++){
			newPoints.push(Qt.point(points[i].x + deltaX, points[i].y + deltaY))
		}
		points = newPoints
	}

	// Affine transforms (i2d::CAffine2d)

	function createTransform(axisX, axisY, translation){
		return {"axisX": axisX, "axisY": axisY, "translation": translation}
	}

	function getIdentityTransform(){
		return createTransform(Qt.point(1, 0), Qt.point(0, 1), Qt.point(0, 0))
	}

	// The deform matrix of the transform applied to the vector
	function applyDeform(transform, vector){
		return Qt.point(transform.axisX.x * vector.x + transform.axisY.x * vector.y,
						transform.axisX.y * vector.x + transform.axisY.y * vector.y)
	}

	function applyTransform(transform, position){
		let deformed = applyDeform(transform, position)

		return Qt.point(deformed.x + transform.translation.x, deformed.y + transform.translation.y)
	}

	// The product of two deform matrices, given by their axes (CMatrix2d::GetMultiplied)
	function multiplyDeform(axisX1, axisY1, axisX2, axisY2){
		let first = createTransform(axisX1, axisY1, Qt.point(0, 0))

		return {"axisX": applyDeform(first, axisX2), "axisY": applyDeform(first, axisY2)}
	}

	// The transform with the deform matrix that keeps the center (CAffine2d(deform, center - deform * center))
	function createTransformAbout(deform, center){
		let transform = createTransform(deform.axisX, deform.axisY, Qt.point(0, 0))
		let deformedCenter = applyDeform(transform, center)
		transform.translation = Qt.point(center.x - deformedCenter.x, center.y - deformedCenter.y)

		return transform
	}

	// i2d::CVector2d::GetOrthogonal
	function getOrthogonal(vector){
		return Qt.point(vector.y, -vector.x)
	}

	function getLength(vector){
		return Math.sqrt(vector.x * vector.x + vector.y * vector.y)
	}

	function getNormalized(vector){
		let length = getLength(vector)

		return length > 0 ? Qt.point(vector.x / length, vector.y / length) : Qt.point(0, 0)
	}

	function addVectors(first, second, secondFactor){
		let factor = secondFactor === undefined ? 1 : secondFactor

		return Qt.point(first.x + second.x * factor, first.y + second.y * factor)
	}

	function subVectors(first, second){
		return Qt.point(first.x - second.x, first.y - second.y)
	}

	function scaleVector(vector, factor){
		return Qt.point(vector.x * factor, vector.y * factor)
	}

	// The frame

	// The nodes of the frame on the screen (CRectControlledShapeBase::CalcNodes), indexed by nodeNode1 ... nodeRotation2
	function calcNodes(parallTransform){
		let axisX = parallTransform.axisX
		let axisY = parallTransform.axisY
		let node1 = parallTransform.translation
		let node2 = addVectors(node1, axisX)
		let node3 = addVectors(node2, axisY)
		let node4 = addVectors(node1, axisY)
		let center = scaleVector(addVectors(node1, node3), 0.5)
		let middle12 = scaleVector(addVectors(node1, node2), 0.5)
		let middle23 = scaleVector(addVectors(node2, node3), 0.5)
		let middle34 = scaleVector(addVectors(node3, node4), 0.5)
		let middle41 = scaleVector(addVectors(node4, node1), 0.5)
		let rotation1 = addVectors(addVectors(node1, axisX, 0.5), axisY, 0.25)
		let rotation2 = addVectors(addVectors(node1, axisX, 0.25), axisY, 0.5)

		let nodes = [node1, node2, node3, node4, center, middle12, middle23, middle34, middle41, rotation1, rotation2]
		let screenNodes = []
		for(let i = 0; i < nodes.length; i++){
			screenNodes.push(getScreenPosition(nodes[i]))
		}

		return screenNodes
	}

	function getScreenNodes(){
		let parallTransform = getParallTransform()

		return parallTransform ? calcNodes(parallTransform) : null
	}

	function hasSizeTickers(){
		return (isEditableWidth && isEditableHeight) || isProportionalScaled
	}

	// CRectControlledShapeBase::IsTickerTouched
	function isTickerTouched(screenPosition){
		let nodes = getScreenNodes()
		if(!nodes){
			return false
		}

		let normalType = isSelected ? DesignScheme.tickerNormal : DesignScheme.tickerInactive
		if(isEditableRotation){
			let rotateType = isSelected ? DesignScheme.tickerRotate : DesignScheme.tickerInactive
			if(isInsideTicker(screenPosition, nodes[nodeRotation1], rotateType)
						|| isInsideTicker(screenPosition, nodes[nodeRotation2], rotateType)){
				return true
			}
		}

		if(hasSizeTickers()){
			for(let i = nodeNode1; i <= nodeNode4; i++){
				if(isInsideTicker(screenPosition, nodes[i], normalType)){
					return true
				}
			}
		}

		if(!isProportionalScaled){
			if(isEditableWidth && (isInsideTicker(screenPosition, nodes[nodeMiddle12], normalType)
								|| isInsideTicker(screenPosition, nodes[nodeMiddle34], normalType))){
				return true
			}
			if(isEditableHeight && (isInsideTicker(screenPosition, nodes[nodeMiddle23], normalType)
								|| isInsideTicker(screenPosition, nodes[nodeMiddle41], normalType))){
				return true
			}
		}

		return false
	}

	// The ticker of the frame under the mouse, the later checks win as in CRectControlledShapeBase::OnMouseButton
	function findMouseMode(screenPosition){
		let nodes = getScreenNodes()
		if(!nodes){
			return mouseModeNone
		}

		let mode = mouseModeNone
		let normalType = DesignScheme.tickerNormal
		if(isEditableRotation){
			let rotateType = isSelected ? DesignScheme.tickerRotate : DesignScheme.tickerInactive
			if(isInsideTicker(screenPosition, nodes[nodeRotation1], rotateType)){
				mode = mouseModeRotation1
			}
			else if(isInsideTicker(screenPosition, nodes[nodeRotation2], rotateType)){
				mode = mouseModeRotation2
			}
		}

		if(hasSizeTickers()){
			let sizeModes = [mouseModeSize1, mouseModeSize2, mouseModeSize3, mouseModeSize4]
			for(let i = nodeNode1; i <= nodeNode4; i++){
				if(isInsideTicker(screenPosition, nodes[i], normalType)){
					mode = sizeModes[i]
					break
				}
			}
		}

		if(!isProportionalScaled){
			if(isEditableWidth){
				if(isInsideTicker(screenPosition, nodes[nodeMiddle12], normalType)){
					mode = mouseModeHeight1
				}
				else if(isInsideTicker(screenPosition, nodes[nodeMiddle34], normalType)){
					mode = mouseModeHeight2
				}
			}
			if(isEditableHeight){
				if(isInsideTicker(screenPosition, nodes[nodeMiddle23], normalType)){
					mode = mouseModeWidth1
				}
				else if(isInsideTicker(screenPosition, nodes[nodeMiddle41], normalType)){
					mode = mouseModeWidth2
				}
			}
		}

		return mode
	}

	// CRectControlledShapeBase::OnMouseButton: a ticker of the frame starts a ticker drag
	function onFrameMouseButton(screenPosition, isDown){
		mouseMode = mouseModeNone
		if(isDown && isSelected){
			mouseMode = findMouseMode(screenPosition)
		}

		if(mouseMode !== mouseModeNone){
			beginTickerDrag()

			return true
		}

		endTickerDrag()

		return false
	}

	// CRectControlledShapeBase::IsParallTouched: the sides of the frame and, if selected, the lines to the rotation tickers
	// (in screen pixels within the logical line width)
	function isParallTouched(parallTransform, screenPosition){
		let lineWidth = DesignScheme.logicalLineWidth
		let nodes = calcNodes(parallTransform)
		for(let i = nodeNode1; i <= nodeNode4; i++){
			let next = i === nodeNode4 ? nodeNode1 : i + 1
			if(AnalyticGeometry.distanceBetweenPointAndSegment2d(screenPosition, nodes[i], nodes[next]) < lineWidth){
				return true
			}
		}

		if(isSelected){
			if(AnalyticGeometry.distanceBetweenPointAndSegment2d(screenPosition, nodes[nodeCenter], nodes[nodeRotation1]) < lineWidth
						|| AnalyticGeometry.distanceBetweenPointAndSegment2d(screenPosition, nodes[nodeCenter], nodes[nodeRotation2]) < lineWidth){
				return true
			}
		}

		return false
	}

	// The transform of a ticker drag of the frame to the logical position (CRectControlledShapeBase::CalcMoveTransform)
	function calcMoveTransform(position, transform){
		let parallPos = transform.translation
		let axisX = transform.axisX
		let axisY = transform.axisY
		let center = addVectors(parallPos, scaleVector(addVectors(axisX, axisY), 0.5))

		switch(mouseMode){
		case mouseModeWidth1:
			return calcScaleTransform(addVectors(parallPos, axisY, 0.5), addVectors(addVectors(parallPos, axisX), axisY, 0.5), position)
		case mouseModeWidth2:
			return calcScaleTransform(addVectors(addVectors(parallPos, axisX), axisY, 0.5), addVectors(parallPos, axisY, 0.5), position)
		case mouseModeHeight1:
			return calcScaleTransform(addVectors(addVectors(parallPos, axisY), axisX, 0.5), addVectors(parallPos, axisX, 0.5), position)
		case mouseModeHeight2:
			return calcScaleTransform(addVectors(parallPos, axisX, 0.5), addVectors(addVectors(parallPos, axisY), axisX, 0.5), position)
		case mouseModeSize1:
			return calcSizeTransform(addVectors(addVectors(parallPos, axisX), axisY), parallPos, position)
		case mouseModeSize2:
			return calcSizeTransform(addVectors(parallPos, axisY), addVectors(parallPos, axisX), position)
		case mouseModeSize3:
			return calcSizeTransform(parallPos, addVectors(addVectors(parallPos, axisX), axisY), position)
		case mouseModeSize4:
			return calcSizeTransform(addVectors(parallPos, axisX), addVectors(parallPos, axisY), position)
		case mouseModeRotation1:
			return calcRotatedTransform(center, addVectors(addVectors(parallPos, axisX, 0.5), axisY, 0.25), position)
		case mouseModeRotation2:
			return calcRotatedTransform(center, addVectors(addVectors(parallPos, axisX, 0.25), axisY, 0.5), position)
		}

		return getIdentityTransform()
	}

	// Scaling along the direction from the center to isPos, so that isPos goes to the projection of shouldPos
	// (CRectControlledShapeBase::CalcScaleTransform)
	function calcScaleTransform(center, isPos, shouldPos){
		let isDelta = subVectors(isPos, center)
		let isLength2 = isDelta.x * isDelta.x + isDelta.y * isDelta.y
		if(isLength2 <= 1e-10){
			return getIdentityTransform()
		}

		let shouldDelta = subVectors(shouldPos, center)
		let isNormalized = scaleVector(isDelta, 1 / Math.sqrt(isLength2))
		let scaleFactor = (shouldDelta.x * isDelta.x + shouldDelta.y * isDelta.y) / isLength2
		let orthogonal = getOrthogonal(isNormalized)

		// isDeform is a reflection: it is its own inverse
		let scaling = multiplyDeform(scaleVector(isNormalized, scaleFactor),
									 isProportionalScaled ? scaleVector(orthogonal, scaleFactor) : orthogonal,
									 isNormalized, orthogonal)

		return createTransformAbout(scaling, center)
	}

	// Proportional scaling about the center (CRectControlledShapeBase::CalcSizeTransform)
	function calcSizeTransform(center, isPos, shouldPos){
		let isDistance = getLength(subVectors(isPos, center))
		let shouldDistance = getLength(subVectors(shouldPos, center))
		if(isDistance <= 1e-10 || shouldDistance <= 1e-10){
			return getIdentityTransform()
		}

		let scale = shouldDistance / isDistance

		return createTransformAbout({"axisX": Qt.point(scale, 0), "axisY": Qt.point(0, scale)}, center)
	}

	// Rotation about the center that turns the direction to isPos into the direction to shouldPos
	// (CRectControlledShapeBase::CalcRotatedTransform)
	function calcRotatedTransform(center, isPos, shouldPos){
		let isDelta = subVectors(isPos, center)
		let shouldDelta = subVectors(shouldPos, center)
		if(getLength(isDelta) <= 1e-10 || getLength(shouldDelta) <= 1e-10){
			return getIdentityTransform()
		}

		let isVector = getNormalized(isDelta)
		let shouldVector = getNormalized(shouldDelta)

		// should * is^-1; is = (isVector, orthogonal) is a reflection, its own inverse
		let rotation = multiplyDeform(shouldVector, getOrthogonal(shouldVector), isVector, getOrthogonal(isVector))

		return createTransformAbout(rotation, center)
	}

	// Ticker interface (CRectControlledShapeBase)

	function getTouchState(screenPosition){
		if(isSelected && isTickerTouched(screenPosition)){
			return touchTicker
		}

		if(isCurveTouched(screenPosition)){
			return isEditablePosition ? touchDraggable : touchInactive
		}

		return touchNone
	}

	function onTickerMouseButton(screenPosition, isDown, button){
		return onFrameMouseButton(screenPosition, isDown)
	}

	// The frame (CRectControlledShapeBase::DrawFigure)
	function drawFigure(ctx){
		let nodes = getScreenNodes()
		if(!nodes){
			return
		}

		ctx.save()
		ctx.strokeStyle = isSelected ? DesignScheme.importantPenColor : DesignScheme.selectionColor
		ctx.lineWidth = 1
		ctx.beginPath()
		ctx.moveTo(nodes[nodeNode1].x, nodes[nodeNode1].y)
		for(let i = nodeNode2; i <= nodeNode4; i++){
			ctx.lineTo(nodes[i].x, nodes[i].y)
		}
		ctx.closePath()
		ctx.stroke()
		ctx.restore()
	}

	// The tickers of the frame (CRectControlledShapeBase::DrawTickers)
	function drawTickers(ctx){
		if(!isSelected || !isEditablePosition){
			return
		}

		let nodes = getScreenNodes()
		if(!nodes){
			return
		}

		if(isEditableRotation){
			ctx.save()
			ctx.strokeStyle = DesignScheme.importantPenColor
			ctx.lineWidth = 1
			ctx.beginPath()
			ctx.moveTo(nodes[nodeCenter].x, nodes[nodeCenter].y)
			ctx.lineTo(nodes[nodeRotation1].x, nodes[nodeRotation1].y)
			ctx.moveTo(nodes[nodeCenter].x, nodes[nodeCenter].y)
			ctx.lineTo(nodes[nodeRotation2].x, nodes[nodeRotation2].y)
			ctx.stroke()
			ctx.restore()

			drawTicker(ctx, nodes[nodeRotation1], DesignScheme.tickerRotate)
			drawTicker(ctx, nodes[nodeRotation2], DesignScheme.tickerRotate)
		}

		drawTicker(ctx, nodes[nodeCenter], DesignScheme.tickerSelectedInactive)

		if(hasSizeTickers()){
			for(let i = nodeNode1; i <= nodeNode4; i++){
				drawTicker(ctx, nodes[i], DesignScheme.tickerNormal)
			}
		}

		if(!isProportionalScaled){
			if(isEditableWidth){
				drawTicker(ctx, nodes[nodeMiddle12], DesignScheme.tickerNormal)
				drawTicker(ctx, nodes[nodeMiddle34], DesignScheme.tickerNormal)
			}
			if(isEditableHeight){
				drawTicker(ctx, nodes[nodeMiddle23], DesignScheme.tickerNormal)
				drawTicker(ctx, nodes[nodeMiddle41], DesignScheme.tickerNormal)
			}
		}
	}

	function beginLogDrag(logPosition){
		let center = getCenter()
		referencePosition = Qt.point(center.x - logPosition.x, center.y - logPosition.y)
	}

	function setLogDragPosition(logPosition){
		moveCenterTo(Qt.point(referencePosition.x + logPosition.x, referencePosition.y + logPosition.y))
		updateModelChanges()
	}
}
