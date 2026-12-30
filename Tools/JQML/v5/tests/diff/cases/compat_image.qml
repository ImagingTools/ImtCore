import QtQuick

Item {
    Image { id: still }
    AnimatedImage { id: anim }
    BorderImage {
        id: edge
        border.left: 4
        border.top: 6
        horizontalTileMode: BorderImage.Repeat
        verticalTileMode: BorderImage.Round
    }
    Component.onCompleted: {
        console.log("image", still.status, still.frameCount, still.currentFrame, still.retainWhileLoading)
        console.log("animation", anim.playing, anim.paused, anim.speed, anim.frameCount, anim.currentFrame)
        console.log("edge", edge.border.top, edge.border.left, edge.border.right, edge.horizontalTileMode, edge.verticalTileMode)
        still.sourceClipRect = Qt.rect(1, 2, 8, 9)
        console.log("clip", still.sourceClipRect.x, still.sourceClipRect.width, still.sourceClipRect.height, still.implicitWidth)
        Qt.quit()
    }
}
