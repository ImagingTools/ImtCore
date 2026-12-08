import QtQuick
import QtTest

// WheelHandler (qquickwheelhandler.cpp): it gets the wheel of its parent before the parent and the items below; the event
// tells the angle, the position in the parent and the modifiers. With a property of the target it adds the rotation
// times rotationScale to it. Disabled, or with the parent disabled, the wheel goes on to the items below (the Flickable).
// The layout of the Agentino terminal: a Flickable below a MouseArea whose WheelHandler reports the wheel to the program.
Item {
    id: root
    width: 300
    height: 300
    property var log: []

    Flickable {
        id: flick
        width: 200
        height: 200
        contentWidth: 200
        contentHeight: 1000
        boundsBehavior: Flickable.StopAtBounds
    }

    MouseArea {
        id: area
        width: 200
        height: 200
        hoverEnabled: true

        WheelHandler {
            id: handler
            onWheel: function(event) {
                root.log.push("wheel " + event.angleDelta.x + "," + event.angleDelta.y + " at " + Math.round(event.x) + "," + Math.round(event.y)
                    + " mods " + event.modifiers + " rotation " + handler.rotation)
            }
        }
    }

    Rectangle {
        id: zoomed
        x: 210
        width: 80
        height: 80
        property real level: 10

        WheelHandler {
            id: zoom
            property: "level"
            rotationScale: 1 / 120
        }
    }

    function show(label) {
        console.log(label, "| flick", Math.round(flick.contentY), "| log", root.log.join("; "))
        root.log = []
    }

    TestCase {
        when: windowShown

        function test_1_handler_takes_the_wheel() {
            mouseWheel(area, 50, 60, 0, -120)
            wait(500)
            show("down")
            mouseWheel(area, 20, 30, 0, 240, Qt.NoButton, Qt.ControlModifier)
            wait(500)
            show("up with Ctrl")
            console.log("active", handler.active, "enabled", handler.enabled, "target", handler.target === area)
        }

        function test_2_disabled_handler() {
            handler.enabled = false
            mouseWheel(area, 50, 60, 0, -120)
            wait(500)
            show("handler disabled")
            handler.enabled = true
            area.enabled = false
            mouseWheel(area, 50, 60, 0, -120)
            wait(500)
            show("area disabled")
            area.enabled = true
        }

        function test_3_property() {
            mouseWheel(zoomed, 10, 10, 0, -120)
            console.log("level", zoomed.level, "rotation", zoom.rotation)
            mouseWheel(zoomed, 10, 10, 0, 360)
            console.log("level", zoomed.level, "rotation", zoom.rotation)
        }
    }
}
