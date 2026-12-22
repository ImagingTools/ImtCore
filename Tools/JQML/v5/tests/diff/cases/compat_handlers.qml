import QtQuick

Item {
    id: root
    TapHandler { id: tap }
    PointHandler { id: point }
    PinchHandler { id: zoom }
    MultiPointTouchArea { id: area }
    PinchArea { id: pinchArea }
    Component.onCompleted: {
        console.log("tap", tap.pressed, tap.tapCount, tap.gesturePolicy, tap.acceptedButtons, TapHandler.DragThreshold, TapHandler.WithinBounds, TapHandler.ReleaseWithinBounds)
        console.log("point", point.active, point.acceptedButtons, point.target === root, point.translation.x, point.translation.y)
        console.log("zoom", zoom.active, zoom.activeScale, zoom.activeRotation, zoom.target === root)
        console.log("area", area.minimumTouchPoints, area.maximumTouchPoints, area.mouseEnabled)
        console.log("pinch", pinchArea.pinch.active, pinchArea.pinch.dragAxis, pinchArea.pinch.minimumScale, pinchArea.pinch.maximumScale, pinchArea.pinch.minimumRotation, pinchArea.pinch.maximumRotation)
        Qt.quit()
    }
}
