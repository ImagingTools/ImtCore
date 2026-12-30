import QtQuick

Flickable {
    id: view
    width: 200
    height: 100
    contentWidth: 440
    contentHeight: 350
    Component.onCompleted: {
        console.log("initial", view.pixelAligned, view.synchronousDrag, view.movingHorizontally, view.movingVertically, view.horizontalVelocity, view.verticalVelocity)
        view.contentY = -27
        view.contentX = 262
        console.log("outside", view.horizontalOvershoot, view.verticalOvershoot, view.atXEnd, view.atYBeginning)
        view.contentX = 30
        view.contentY = 35
        console.log("inside", view.horizontalOvershoot, view.verticalOvershoot)
        view.flick(-500, 0)
        console.log("fling", view.moving, view.movingHorizontally, view.movingVertically, view.flickingHorizontally, view.flickingVertically)
        view.cancelFlick()
        console.log("stop", view.moving, view.flicking, view.horizontalVelocity, view.verticalVelocity)
        Qt.quit()
    }
}
