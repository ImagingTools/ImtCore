import QtQuick
import QtTest

Item {
    id: root
    width: 150
    height: 100
    property string trace: ""
    TapHandler {
        id: tap
        longPressThreshold: 0.1
        onTapped: root.trace += "t"
        onSingleTapped: root.trace += "s"
        onDoubleTapped: root.trace += "d"
        onLongPressed: root.trace += "l"
    }
    TestCase {
        name: "TapSignals"
        when: windowShown
        function test_taps() {
            mouseClick(root, 10, 10, Qt.LeftButton)
            console.log("one", tap.tapCount, root.trace)
            mouseClick(root, 10, 10, Qt.LeftButton)
            console.log("two", tap.tapCount, root.trace)
            mouseDoubleClickSequence(root, 30, 30, Qt.LeftButton)
            console.log("double", tap.tapCount, root.trace)
            mousePress(root, 70, 50, Qt.LeftButton)
            wait(250)
            console.log("held", tap.pressed, root.trace)
            mouseRelease(root, 70, 50, Qt.LeftButton)
            console.log("up", tap.pressed, root.trace)
        }
    }
}
