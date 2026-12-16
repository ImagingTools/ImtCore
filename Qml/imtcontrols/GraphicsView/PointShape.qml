import QtQuick 2.12
import Acf 1.0
import com.imtcore.imtqml 1.0

import imtcontrols 1.0


// A point (Point2dShape of imt2d) as iview::CPinShape: the pin ticker is touched and moves the point; the point is
// also drawn as a circle of a fixed size on the screen in the colors of the model
PinShape {
	id: pointShape

	property real pointRadius: DesignScheme.shapePointSize;
	property string color: Style.borderColor;
	property string borderColor: color;
	property int borderWidth: 1;
	property real brashAlpha: 1
	property real penAlpha: 1

	function draw(ctx, transformMatrixArg){
		let centerScreen = getScreenPosition(pointShape.center)

		ctx.save()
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
		ctx.restore()

		drawPin(ctx)
	}
}
