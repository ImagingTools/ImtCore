import QtQuick 2.12

import imtcontrols 1.0


/**
	A position as iview::CStarShape: drawn as a green cross, touched and moved as the pin (CPinShape).
*/
PinShape {
	id: starShape

	property string color: "#00ff00"

	function draw(ctx, transformMatrixArg){
		let screenPosition = getScreenPosition(center)
		let x = Math.round(screenPosition.x)
		let y = Math.round(screenPosition.y)

		ctx.save()
		ctx.strokeStyle = color
		ctx.lineWidth = 3
		ctx.beginPath()
		ctx.moveTo(x - 5, y - 5)
		ctx.lineTo(x + 5, y + 5)
		ctx.moveTo(x + 5, y - 5)
		ctx.lineTo(x - 5, y + 5)
		ctx.stroke()
		ctx.restore()
	}
}
