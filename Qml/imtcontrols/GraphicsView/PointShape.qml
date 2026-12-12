import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0

import imtcontrols 1.0


// A point (Point2dShape of imt2d): a circle of a fixed size on the screen at a logical position
BoundingBox {
	id: pointShape

	property var center: Qt.point(0,0);
	property real pointRadius: DesignScheme.shapePointSize;
	property string color: Style.borderColor;
	property string borderColor: color;
	property int borderWidth: 1;
	property real brashAlpha: 1
	property real penAlpha: 1

	function draw(ctx, transformMatrixArg){
		let centerScreen = getScreenPosition(pointShape.center)

		ctx.beginPath()
		ctx.arc(centerScreen.x, centerScreen.y, pointShape.pointRadius, 0, 2 * Math.PI, true)
		ctx.closePath()

		ctx.fillStyle = isSelected ? DesignScheme.selectionColor : pointShape.color
		ctx.globalAlpha = pointShape.brashAlpha
		ctx.fill()

		ctx.strokeStyle = isSelected ? DesignScheme.selectionColor : pointShape.borderColor
		ctx.lineWidth = pointShape.borderWidth
		ctx.globalAlpha = pointShape.penAlpha
		ctx.stroke()

		ctx.globalAlpha = 1
	}

	function isInside(xArg, yArg){
		let centerScreen = getScreenPosition(pointShape.center)
		let distance = AnalyticGeometry.distanceBetweenPoints2d(centerScreen, Qt.point(xArg, yArg))

		return distance <= pointShape.pointRadius + Style.marginS
	}

	function getBoundingBoxPoints(){
		let pointsObj = ({});

		pointsObj.topLeftPoint = Qt.point(pointShape.center.x, pointShape.center.y)
		pointsObj.topRightPoint = Qt.point(pointShape.center.x, pointShape.center.y)
		pointsObj.bottomLeftPoint = Qt.point(pointShape.center.x, pointShape.center.y)
		pointsObj.bottomRightPoint = Qt.point(pointShape.center.x, pointShape.center.y)

		return pointsObj;
	}

	function getBoundingBoxWidth(pointsBB){
		return 0
	}

	function getBoundingBoxHeight(pointsBB){
		return 0
	}

	function setCoordinateShift(deltaX, deltaY){
		let centerScreen = getScreenPosition(pointShape.center)
		pointShape.center = getLogPosition(Qt.point(centerScreen.x + deltaX, centerScreen.y + deltaY))
	}
}
