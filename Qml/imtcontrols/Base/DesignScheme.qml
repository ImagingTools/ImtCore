pragma Singleton
import QtQuick 2.12


QtObject {
	id: scheme;

	property real shapePointSize: 4;
	property real shapeSelectedPointSize: 6;
	property int boundingBoxLineWidth: 2;
	property int boundingBoxControlPointLineWidth: 1;
	property int boundingBoxControlPointRadius: 5;
	property string boundingBoxBorderColor: "#3a3b3b"

	property int selectionLineWidth: 4;
	property string selectionColor: "orange"

	// Tickers of editable shapes as in iview::IColorSchema / CColorSchemaBase
	// Ticker types (iview::IColorSchema::TickerType)
	readonly property int tickerSmall: 0
	readonly property int tickerInactiveSmall: 1
	readonly property int tickerSelectedInactiveSmall: 2
	readonly property int tickerNormal: 3
	readonly property int tickerInactive: 4
	readonly property int tickerSelectedInactive: 5
	readonly property int tickerMove: 6
	readonly property int tickerMoveCenter: 7
	readonly property int tickerInsert: 8
	readonly property int tickerDelete: 9
	readonly property int tickerRotate: 10
	readonly property int tickerSkew: 11
	readonly property int tickerCheckboxOn: 12
	readonly property int tickerCheckboxOff: 13

	property int tickerSize: 4
	property int smallTickerSize: 2
	// Line width in screen pixels within which a line of a shape is touched (IColorSchema::GetLogicalLineWidth)
	property int logicalLineWidth: 4

	// Colors of the default iview::CColorSchema
	property string tickerPenColor: "#00c0ff"           // SP_TICKER
	property string selectedTickerPenColor: "#800080"   // SP_SELECTED_TICKER
	property string tickerBrushColor: "#8080ff"         // SB_TICKER
	property string selectedTickerBrushColor: "#ff8080" // SB_SELECTED_TICKER
	property string importantPenColor: "#ff00ff"        // SP_IMPORTANT
	property string importantBrushColor: "#0000ff"      // SB_IMPORTANT
	property string backgroundBrushColor: "#ffffff"     // SB_BACKGROUND

	function isSmallTicker(tickerType){
		return tickerType === tickerSmall || tickerType === tickerInactiveSmall || tickerType === tickerSelectedInactiveSmall
	}

	// The box of the ticker relative to its position in which it is touched (CColorSchemaBase::GetTickerBox):
	// left and top inclusive, right and bottom exclusive
	function getTickerBox(tickerType){
		let size = isSmallTicker(tickerType) ? smallTickerSize : tickerSize

		return {"left": -size - 1, "top": -size - 1, "right": size + 2, "bottom": size + 2}
	}

	// Whether the screen position touches the ticker at the screen position tickerPosition (pixel positions as in ACF)
	function isInsideTicker(position, tickerPosition, tickerType){
		let box = getTickerBox(tickerType)
		let deltaX = Math.round(position.x) - Math.round(tickerPosition.x)
		let deltaY = Math.round(position.y) - Math.round(tickerPosition.y)

		return deltaX >= box.left && deltaX < box.right && deltaY >= box.top && deltaY < box.bottom
	}

	// Draws the ticker as CColorSchemaBase::DrawTicker
	function drawTicker(ctx, point, tickerType){
		let size = isSmallTicker(tickerType) ? smallTickerSize : tickerSize
		let x = Math.round(point.x)
		let y = Math.round(point.y)
		let left = x - size
		let top = y - size
		let extent = 2 * size + 1

		ctx.save()
		ctx.lineWidth = 1
		ctx.globalAlpha = 1

		switch(tickerType){
		case tickerInactive:
		case tickerInactiveSmall:
		case tickerSelectedInactive:
		case tickerSelectedInactiveSmall:
		case tickerMoveCenter:
			ctx.strokeStyle = (tickerType === tickerInactive || tickerType === tickerInactiveSmall) ? tickerPenColor : selectedTickerPenColor
			ctx.beginPath()
			ctx.moveTo(left, y + 0.5)
			ctx.lineTo(left + extent, y + 0.5)
			ctx.moveTo(x + 0.5, top)
			ctx.lineTo(x + 0.5, top + extent)
			ctx.stroke()
			break
		case tickerCheckboxOn:
		case tickerCheckboxOff:
			ctx.strokeStyle = importantPenColor
			ctx.fillStyle = tickerType === tickerCheckboxOn ? importantBrushColor : backgroundBrushColor
			ctx.beginPath()
			ctx.rect(left + 0.5, top + 0.5, extent - 1, extent - 1)
			ctx.fill()
			ctx.stroke()
			break
		case tickerRotate:
			ctx.strokeStyle = tickerPenColor
			ctx.fillStyle = tickerBrushColor
			ctx.beginPath()
			ctx.rect(left + 0.5, top + 0.5, extent - 1, extent - 1)
			ctx.fill()
			ctx.stroke()
			break
		default:{
			let isSelected = tickerType === tickerMove || tickerType === tickerInsert || tickerType === tickerDelete
			ctx.strokeStyle = (isSelected || tickerType === tickerSkew) ? selectedTickerPenColor : tickerPenColor
			ctx.fillStyle = isSelected ? selectedTickerBrushColor : tickerBrushColor
			let radius = extent / 2
			ctx.beginPath()
			ctx.arc(left + radius, top + radius, radius - 0.5, 0, 2 * Math.PI, false)
			ctx.fill()
			ctx.stroke()

			if(tickerType === tickerInsert){
				ctx.beginPath()
				ctx.moveTo(left + 1, y + 0.5)
				ctx.lineTo(left + extent - 1, y + 0.5)
				ctx.moveTo(x + 0.5, top + 1)
				ctx.lineTo(x + 0.5, top + extent - 1)
				ctx.stroke()
			}
			else if(tickerType === tickerDelete){
				let margin = 2.42
				ctx.beginPath()
				ctx.moveTo(left + margin, top + margin)
				ctx.lineTo(left + extent - margin, top + extent - margin)
				ctx.moveTo(left + extent - margin, top + margin)
				ctx.lineTo(left + margin, top + extent - margin)
				ctx.stroke()
			}
			break
		}
		}

		ctx.restore()
	}

	function drawNode(ctx, point, radius){
		if(radius == 0 || radius == undefined){
			radius = shapePointSize;
		}
		ctx.moveTo(point.x, point.y);
		ctx.arc(point.x, point.y, radius,  0, 2 * Math.PI, true);
		// ctx.stroke();
		// ctx.fill();
	}

	function drawSelectedNode(ctx, point, radius){
		if(radius == 0 || radius == undefined){
			radius = shapeSelectedPointSize;
		}
		ctx.moveTo(point.x, point.y);
		ctx.arc(point.x, point.y, radius,  0, 2 * Math.PI, true);
		// ctx.stroke();
		// ctx.fill();
	}


	function drawBoundingBoxBorder(ctx, cornerPointList, matrix){
		ctx.strokeStyle = boundingBoxBorderColor;
		ctx.lineWidth = boundingBoxLineWidth

		ctx.beginPath()
		let topLeftPoint = cornerPointList.topLeftPoint
		let topRightPoint = cornerPointList.topRightPoint
		let bottomLeftPoint = cornerPointList.bottomLeftPoint
		let bottomRightPoint = cornerPointList.bottomRightPoint
		if(matrix !== undefined){
			topLeftPoint = LinearAlgebra.transformPoint2d(topLeftPoint, matrix)
			topRightPoint = LinearAlgebra.transformPoint2d(topRightPoint, matrix)
			bottomLeftPoint = LinearAlgebra.transformPoint2d(bottomLeftPoint, matrix)
			bottomRightPoint = LinearAlgebra.transformPoint2d(bottomRightPoint, matrix)
		}

		ctx.moveTo(topLeftPoint.x, topLeftPoint.y)

		ctx.lineTo(topRightPoint.x, topRightPoint.y)
		ctx.lineTo(bottomRightPoint.x, bottomRightPoint.y)
		ctx.lineTo(bottomLeftPoint.x, bottomLeftPoint.y)
		ctx.lineTo(topLeftPoint.x, topLeftPoint.y)

		ctx.stroke();
		ctx.closePath();
	}

	function drawBoundingBoxRotationControl(ctx, cornerPointList, matrix){
		ctx.strokeStyle = boundingBoxBorderColor;
		ctx.fillStyle = boundingBoxBorderColor;
		ctx.lineWidth = boundingBoxLineWidth

		let topLeftPoint = cornerPointList.topLeftPoint
		let topRightPoint = cornerPointList.topRightPoint
		let bottomLeftPoint = cornerPointList.bottomLeftPoint
		let bottomRightPoint = cornerPointList.bottomRightPoint


		let bottomLeftRotation =  Qt.point(topLeftPoint.x + (topRightPoint.x - topLeftPoint.x)/3, topLeftPoint.y + 2 * (bottomRightPoint.y - topRightPoint.y)/3)
		let bottomRightRotation = Qt.point(topLeftPoint.x + 2 * (topRightPoint.x - topLeftPoint.x)/3, topLeftPoint.y + 2 *(bottomRightPoint.y - topRightPoint.y)/3)
		let topLeftRotation = Qt.point(topLeftPoint.x + (topRightPoint.x - topLeftPoint.x)/3, topLeftPoint.y + (bottomRightPoint.y - topRightPoint.y)/3)
		let topRightRotation = Qt.point(topLeftPoint.x + 2 * (topRightPoint.x - topLeftPoint.x)/3, topLeftPoint.y + (bottomRightPoint.y - topRightPoint.y)/3)

		let center = Qt.point((topLeftRotation.x + topRightRotation.x)/2, (topRightRotation.y + bottomLeftRotation.y)/2)

		if(matrix !== undefined){
			bottomLeftRotation = LinearAlgebra.transformPoint2d(bottomLeftRotation, matrix)
			bottomRightRotation = LinearAlgebra.transformPoint2d(bottomRightRotation, matrix)
			topLeftRotation = LinearAlgebra.transformPoint2d(topLeftRotation, matrix)
			topRightRotation = LinearAlgebra.transformPoint2d(topRightRotation, matrix)

			center =  LinearAlgebra.transformPoint2d(center, matrix)
		}


		ctx.beginPath()
		ctx.moveTo(bottomLeftRotation.x, bottomLeftRotation.y);
		ctx.lineTo(topLeftRotation.x, topLeftRotation.y);
		ctx.lineTo(topRightRotation.x, topRightRotation.y);

		ctx.stroke();
		ctx.closePath();

		let centerX = (topLeftRotation.x + topRightRotation.x)/2
		let centerY = (topRightRotation.y + bottomLeftRotation.y)/2
		ctx.beginPath()
		ctx.moveTo(center.x, center.y);
		ctx.arc(center.x, center.y, shapePointSize,  0, 2 * Math.PI, true);
		ctx.stroke();
		ctx.fill()
		ctx.closePath();
	}

	function drawBoundingBoxControlPoint(ctx, point, matrix, color){
		let radius = boundingBoxControlPointRadius;
		if(matrix !== undefined){
			point = LinearAlgebra.transformPoint2d(point, matrix)
		}
		ctx.strokeStyle = color !== undefined ? color : boundingBoxBorderColor;
		ctx.fillStyle = color !== undefined ? color : boundingBoxBorderColor;
		ctx.lineWidth = boundingBoxLineWidth

		ctx.moveTo(point.x, point.y)
		ctx.beginPath()
		ctx.arc(point.x, point.y, radius, 0, 2*Math.PI, true);
		ctx.stroke()
		ctx.fill()
		ctx.closePath();
	}

	function drawEditPoint(ctx, point, color){
		let radius = boundingBoxControlPointRadius;
		ctx.strokeStyle = color !== undefined ? color : boundingBoxBorderColor;
		ctx.fillStyle = color !== undefined ? color : boundingBoxBorderColor;
		ctx.lineWidth = boundingBoxLineWidth

		ctx.moveTo(point.x, point.y)
		ctx.beginPath()
		ctx.arc(point.x, point.y, radius, 0, 2*Math.PI, true);
		ctx.stroke()
		ctx.fill()
		ctx.closePath();
	}

	function drawPoint(ctx, point, radius , color, borderColor, lineWidth){
		ctx.strokeStyle = borderColor
		ctx.fillStyle = color
		ctx.lineWidth = lineWidth

		ctx.moveTo(point.x, point.y)
		ctx.beginPath()
		ctx.arc(point.x, point.y, radius, 0, 2*Math.PI, true);
		ctx.stroke()
		ctx.fill()
		ctx.closePath();
	}

}
