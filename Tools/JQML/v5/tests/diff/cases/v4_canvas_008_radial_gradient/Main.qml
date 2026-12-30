import QtQuick

// createRadialGradient(x0, y0, r0, x1, y1, r1) gives a gradient with addColorStop(); it is a valid fillStyle and strokeStyle.
// The colors it paints are compared in test/canvas-radial-gradient.mjs.
Item {
    width: 40
    height: 40

    Canvas {
        id: canvas
        width: 40
        height: 40
        onPaint: {
            var ctx = getContext("2d")
            console.log("has", typeof ctx.createRadialGradient)
            var g = ctx.createRadialGradient(20, 20, 0, 20, 20, 20)
            console.log("gradient", typeof g, typeof g.addColorStop)
            g.addColorStop(0, "#ff0000")
            g.addColorStop(1, "#0000ff")
            ctx.fillStyle = g
            console.log("fillStyle is the gradient", ctx.fillStyle === g)
            ctx.fillRect(0, 0, 40, 40)
            ctx.strokeStyle = g
            console.log("strokeStyle is the gradient", ctx.strokeStyle === g)
            var h = ctx.createRadialGradient(10, 10, 5, 30, 30, 15)
            console.log("second gradient", typeof h, h !== g)
            ctx.fillStyle = "#00ff00"
            console.log("a color replaces it", ctx.fillStyle)
            Qt.quit()
        }
        Component.onCompleted: requestPaint()
    }
}
