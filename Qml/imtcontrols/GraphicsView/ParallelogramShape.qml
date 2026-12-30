import QtQuick 2.12

import imtcontrols 1.0


/**
	A parallelogram as iview::CParallelogramShape (i2d::CParallelogram): node 11 at translation, node 21 at
	translation + axisX, node 12 at translation + axisY, node 22 at translation + axisX + axisY.
	Selected, node 12 changes the height (axisY), node 21 the width (axisX), node 22 rotates; the shape is moved by the
	view at the edges.
*/
GraphicsShapeBase {
	id: parallelogramShape

	property var translation: Qt.point(0, 0)
	property var axisX: Qt.point(1, 0)
	property var axisY: Qt.point(0, 1)

	property string color: "transparent"
	property string borderColor: "#000000"
	property int lineWidth: 1
	property real brashAlpha: 1
	property real penAlpha: 1

	// The flags and their defaults as in CParallelogramShape
	property bool isEditableRotation: true
	property bool isEditableWidth: true
	property bool isEditableHeight: true
	property bool isEditableAngle: false
	property bool isProportionalScaled: true
	property bool areAxesEqual: false

	readonly property int nodeNone: -1
	readonly property int node11: 0
	readonly property int node12: 1
	readonly property int node22: 2
	readonly property int node21: 3
	property int editNode: nodeNone

	property var referencePosition: Qt.point(0, 0)

	hasTickers: true
	canSelect: true

	// i2d::CParallelogram::GetCenter: the middle of the diagonal
	function getCenter(){
		return Qt.point(translation.x + (axisX.x + axisY.x) / 2, translation.y + (axisX.y + axisY.y) / 2)
	}

	function getLogNodes(){
		return [
			translation,
			Qt.point(translation.x + axisY.x, translation.y + axisY.y),
			Qt.point(translation.x + axisX.x + axisY.x, translation.y + axisX.y + axisY.y),
			Qt.point(translation.x + axisX.x, translation.y + axisX.y)
		]
	}

	// CParallelogramShape::CalcNodes (indices node11, node12, node22, node21)
	function getNodes(){
		let logNodes = getLogNodes()
		let nodes = []
		for(let i = 0; i < logNodes.length; i++){
			nodes.push(getScreenPosition(logNodes[i]))
		}

		return nodes
	}

	function getTickerBoxType(){
		return isSelected ? DesignScheme.tickerNormal : DesignScheme.tickerInactive
	}

	function isNodeEditable(node){
		switch(node){
		case node12:
			return isEditableHeight || isEditableAngle
		case node21:
			return isEditableWidth || isEditableAngle
		case node22:
			return isEditableRotation
		}

		return false
	}

	// CParallelogramShape::IsTickerTouched, the node a mouse press edits (node 12, 21, 22 in this order)
	function findEditNode(screenPosition){
		let nodes = getNodes()
		let tickerType = getTickerBoxType()
		let candidates = [node12, node21, node22]
		for(let i = 0; i < candidates.length; i++){
			let node = candidates[i]
			if(isNodeEditable(node) && isInsideTicker(screenPosition, nodes[node], tickerType)){
				return node
			}
		}

		return nodeNone
	}

	function getViewScale(){
		let matrix = getScreenTransform().matrix

		return getApproxScale(matrix[0][0], matrix[0][1], matrix[1][0], matrix[1][1])
	}

	// CParallelogramShape::IsCurveTouched: an edge in logical coordinates, the distance scaled to the screen.
	// The edges start at the translation (node 11); ACF takes GetCenter() there, which shifts the touched edges by
	// half of the diagonal (see the implementation proposal, phase 4).
	function isCurveTouched(screenPosition){
		let position = getLogPosition(screenPosition)
		let viewScale = getViewScale()
		let logNodes = getLogNodes()
		for(let i = 0; i < 4; i++){
			let distance = AnalyticGeometry.distanceBetweenPointAndSegment2d(position, logNodes[i], logNodes[(i + 1) % 4])
			if(viewScale * distance < DesignScheme.logicalLineWidth){
				return true
			}
		}

		return false
	}

	// Ticker interface

	function getTouchState(screenPosition){
		if(isSelected && findEditNode(screenPosition) !== nodeNone){
			return touchTicker
		}

		if(isCurveTouched(screenPosition)){
			return isEditablePosition ? touchDraggable : touchInactive
		}

		return touchNone
	}

	function onTickerMouseButton(screenPosition, isDown, button){
		if(isDown){
			let node = findEditNode(screenPosition)
			if(node !== nodeNone){
				editNode = node
				beginTickerDrag()

				return true
			}
		}

		endTickerDrag()

		return false
	}

	function getLength(vector){
		return Math.sqrt(vector.x * vector.x + vector.y * vector.y)
	}

	function scaled(vector, factor){
		return Qt.point(vector.x * factor, vector.y * factor)
	}

	function normalized(vector, length){
		let vectorLength = getLength(vector)
		if(vectorLength < 1e-12){
			return vector
		}

		return scaled(vector, length / vectorLength)
	}

	// CParallelogramShape::OnMouseMove
	function onTickerMouseMove(screenPosition){
		if(!isTickerDragActive){
			return false
		}

		let epsilon = 1e-8
		let cp = getLogPosition(screenPosition)
		let delta = Qt.point(cp.x - translation.x, cp.y - translation.y)
		let newAxisX = axisX
		let newAxisY = axisY
		let axisXLength = getLength(axisX)
		let axisYLength = getLength(axisY)

		switch(editNode){
		case node12:
			if(isEditableHeight){
				if(isEditableAngle){
					newAxisY = delta
				}
				else{
					if(Math.abs(axisYLength) <= epsilon){
						return true
					}

					let newAxisYLength = (axisY.x * delta.x + axisY.y * delta.y) / axisYLength
					if(Math.abs(newAxisYLength) <= epsilon * 2){
						return true
					}

					newAxisY = scaled(axisY, newAxisYLength / axisYLength)
				}
			}
			else if(isEditableAngle){
				newAxisY = normalized(delta, axisYLength)
				if(isEditableWidth){
					newAxisX = Qt.point(axisX.x + axisY.x - newAxisY.x, axisX.y + axisY.y - newAxisY.y)
				}
			}

			if(isProportionalScaled){
				if(Math.abs(axisYLength) > epsilon){
					newAxisX = scaled(newAxisX, getLength(newAxisY) / axisYLength)
				}
			}
			else if(areAxesEqual){
				newAxisX = normalized(newAxisX, getLength(newAxisY))
			}
			break

		case node21:
			if(isEditableWidth){
				if(isEditableAngle){
					newAxisX = delta
				}
				else{
					if(Math.abs(axisXLength) <= epsilon){
						return true
					}

					let newAxisXLength = (axisX.x * delta.x + axisX.y * delta.y) / axisXLength
					if(Math.abs(newAxisXLength) <= epsilon * 2){
						return true
					}

					newAxisX = scaled(axisX, newAxisXLength / axisXLength)
				}
			}
			else if(isEditableAngle){
				newAxisX = normalized(delta, axisXLength)
				newAxisY = Qt.point(axisX.x + axisY.x - newAxisX.x, axisX.y + axisY.y - newAxisX.y)
			}

			if(isProportionalScaled){
				if(Math.abs(axisXLength) > epsilon){
					newAxisY = scaled(newAxisY, getLength(newAxisX) / axisXLength)
				}
			}
			else if(areAxesEqual){
				newAxisY = normalized(newAxisY, getLength(newAxisX))
			}
			break

		case node22:
			if(isEditableRotation){
				// the deformation is rotated by the angle between the old and the new diagonal
				let diagonal = Qt.point(axisX.x + axisY.x, axisX.y + axisY.y)
				let diagonalLength = getLength(diagonal)
				let newDiagonalLength = getLength(delta)
				if(diagonalLength > epsilon && newDiagonalLength > epsilon * 2){
					let angle = Math.atan2(delta.y, delta.x) - Math.atan2(diagonal.y, diagonal.x)
					let cos = Math.cos(angle)
					let sin = Math.sin(angle)
					axisX = Qt.point(cos * axisX.x - sin * axisX.y, sin * axisX.x + cos * axisX.y)
					axisY = Qt.point(cos * axisY.x - sin * axisY.y, sin * axisY.x + cos * axisY.y)
					updateModelChanges()
				}
			}

			return true

		default:
			break
		}

		axisX = newAxisX
		axisY = newAxisY
		updateModelChanges()

		return true
	}

	// CParallelogramShape::BeginLogDrag, SetLogDragPosition: the center follows the mouse
	function beginLogDrag(logPosition){
		let center = getCenter()
		referencePosition = Qt.point(center.x - logPosition.x, center.y - logPosition.y)
	}

	function setLogDragPosition(logPosition){
		let center = getCenter()
		translation = Qt.point(translation.x + referencePosition.x + logPosition.x - center.x,
							   translation.y + referencePosition.y + logPosition.y - center.y)
		updateModelChanges()
	}

	// Drawing (CParallelogramShape::Draw: DrawFigure, DrawTickers)

	function draw(ctx, transformMatrixArg){
		let nodes = getNodes()

		ctx.save()
		if(lineDashArray.length && !isSelected){
			ctx.setLineDash(lineDashArray)
		}
		ctx.beginPath()
		ctx.moveTo(nodes[0].x, nodes[0].y)
		for(let i = 1; i < 4; i++){
			ctx.lineTo(nodes[i].x, nodes[i].y)
		}
		ctx.closePath()
		ctx.fillStyle = color
		ctx.globalAlpha = brashAlpha
		ctx.fill()
		ctx.globalAlpha = isSelected ? 1 : penAlpha
		ctx.strokeStyle = isSelected ? DesignScheme.selectionColor : borderColor
		ctx.lineWidth = isSelected ? DesignScheme.selectionLineWidth : lineWidth
		ctx.stroke()
		ctx.restore()

		if(isSelected){
			drawTicker(ctx, nodes[node11], DesignScheme.tickerSelectedInactive)
			drawTicker(ctx, nodes[node12], isNodeEditable(node12) ? DesignScheme.tickerNormal : DesignScheme.tickerSelectedInactive)
			drawTicker(ctx, nodes[node21], isNodeEditable(node21) ? DesignScheme.tickerNormal : DesignScheme.tickerSelectedInactive)
			if(isEditableRotation){
				drawTicker(ctx, nodes[node22], DesignScheme.tickerRotate)
			}
		}
	}

	// Older view interface

	function isInside(xArg, yArg){
		return getTouchState(Qt.point(xArg, yArg)) !== touchNone
	}

	function getBoundingBoxPoints(){
		let logNodes = getLogNodes()
		let minX = logNodes[0].x
		let maxX = minX
		let minY = logNodes[0].y
		let maxY = minY
		for(let i = 1; i < 4; i++){
			minX = Math.min(minX, logNodes[i].x)
			maxX = Math.max(maxX, logNodes[i].x)
			minY = Math.min(minY, logNodes[i].y)
			maxY = Math.max(maxY, logNodes[i].y)
		}

		return {
			"topLeftPoint": Qt.point(minX, minY),
			"topRightPoint": Qt.point(maxX, minY),
			"bottomRightPoint": Qt.point(maxX, maxY),
			"bottomLeftPoint": Qt.point(minX, maxY)
		}
	}

	function setCoordinateShift(deltaX, deltaY){
		let center = getCenter()
		let screenCenter = getScreenPosition(center)
		beginLogDrag(center)
		setLogDragPosition(getLogPosition(Qt.point(screenCenter.x + deltaX, screenCenter.y + deltaY)))
	}
}
