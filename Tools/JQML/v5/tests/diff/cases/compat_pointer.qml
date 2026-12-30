import QtQuick
import QtTest

Item {
    id: root
    width: 220
    height: 120
    property int taps: 0
    Item {
        id: target
        width: 120
        height: 100
        PointHandler { id: point }
        TapHandler { id: tap; onTapped: root.taps++ }
    }
    TestCase {
        name: "PassiveHandlers"
        when: windowShown
        function test_press() {
            mousePress(root, 20, 20, Qt.LeftButton)
            console.log("press", point.active, tap.pressed, tap.active, point.point.pressPosition.x)
            mouseMove(root, 23, 24, 10, Qt.LeftButton)
            console.log("move", point.translation.x, point.translation.y, tap.pressed)
            mouseRelease(root, 23, 24, Qt.LeftButton)
            console.log("tap", point.active, tap.pressed, tap.tapCount, root.taps)
            mousePress(root, 25, 30, Qt.LeftButton)
            mouseMove(root, 105, 65, 10, Qt.LeftButton)
            console.log("drag", point.active, tap.pressed, point.translation.x, point.translation.y)
            mouseRelease(root, 105, 65, Qt.LeftButton)
            console.log("end", point.active, root.taps)
        }
    }
}
