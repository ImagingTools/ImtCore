import QtQuick
import QtTest

Item {
    id: root
    width: 200
    height: 140
    MultiPointTouchArea {
        id: area
        x: 10
        y: 10
        width: 160
        height: 100
        touchPoints: [TouchPoint { id: first }, TouchPoint { id: second }]
        onPressed: function(points){ console.log("press", points.length, first.pressed, first.x, first.y, first.sceneX, first.sceneY) }
        onUpdated: function(points){ console.log("move", first.startX, first.previousX, first.x, second.pressed) }
        onReleased: function(points){ console.log("released", points.length, first.pressed) }
    }
    TestCase {
        name: "MultiTouch"
        when: windowShown
        function test_mouse() {
            mousePress(root, 30, 40, Qt.LeftButton)
            mouseMove(root, 40, 50, 20, Qt.LeftButton)
            mouseRelease(root, 40, 50, Qt.LeftButton)
            area.mouseEnabled = false
            mouseClick(root, 30, 40)
            console.log("done", first.pressed)
        }
    }
}
