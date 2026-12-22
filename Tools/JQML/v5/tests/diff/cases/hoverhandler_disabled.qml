import QtQuick
import QtTest

// HoverHandler in disabled items (Qt 6.12 delivers hover into them): a handler of a disabled item and of its child,
// a MouseArea in a disabled item (its own enabled is true) has containsMouse, a blocking handler of a disabled item;
// a handler disabled is left at once and hovered again with the next move; hovered follows a drag with a button held
Item {
    id: root
    width: 400; height: 300
    Rectangle {
        id: d
        x: 10; y: 10; width: 100; height: 100
        enabled: false
        HoverHandler { id: dh; onHoveredChanged: console.log("   [d hovered", hovered + "]") }
        Rectangle {
            id: child
            x: 10; y: 10; width: 40; height: 40
            HoverHandler { id: ch; onHoveredChanged: console.log("   [child hovered", hovered + "]") }
        }
        MouseArea { id: dm; x: 60; y: 60; width: 30; height: 30; hoverEnabled: true; onContainsMouseChanged: console.log("   [dm contains", containsMouse + "]") }
    }
    Rectangle {
        id: under
        x: 200; y: 10; width: 100; height: 100
        HoverHandler { id: uh; onHoveredChanged: console.log("   [under hovered", hovered + "]") }
        Rectangle {
            id: disabledTop
            x: 0; y: 0; width: 50; height: 50
            enabled: false
            HoverHandler { id: th; blocking: true; onHoveredChanged: console.log("   [disabledTop hovered", hovered + "]") }
        }
    }
    Rectangle {
        id: h
        x: 10; y: 200; width: 50; height: 50
        HoverHandler { id: hh; onHoveredChanged: console.log("   [h hovered", hovered + "]") }
    }
    TestCase {
        name: "Disabled"
        when: windowShown
        function test_a() {
            mouseMove(root, 395, 295)
            mouseMove(root, 100, 100)
            console.log("in disabled", dh.hovered, ch.hovered, dm.containsMouse)
            mouseMove(root, 30, 30)
            console.log("in disabled child", dh.hovered, ch.hovered)
            mouseMove(root, 80, 80)
            console.log("in disabled area", dh.hovered, ch.hovered, dm.containsMouse)
            d.enabled = true
            mouseMove(root, 81, 81)
            console.log("enabled now", dh.hovered, dm.containsMouse)
            d.enabled = false
            mouseMove(root, 80, 80)
            console.log("disabled again", dh.hovered, dm.containsMouse)
            mouseMove(root, 210, 20)
            console.log("disabled blocking top", th.hovered, uh.hovered)
            mouseMove(root, 280, 80)
            console.log("under only", th.hovered, uh.hovered)
            mouseMove(root, 30, 220)
            console.log("h", hh.hovered, hh.active)
            hh.enabled = false
            console.log("h handler disabled", hh.hovered)
            hh.enabled = true
            console.log("h handler enabled", hh.hovered)
            mouseMove(root, 31, 221)
            console.log("h handler enabled moved", hh.hovered)
            mousePress(root, 31, 221)
            mouseMove(root, 200, 280, -1, Qt.LeftButton)
            console.log("h pressed dragged out", hh.hovered)
            mouseMove(root, 32, 222, -1, Qt.LeftButton)
            console.log("h pressed dragged back", hh.hovered)
            mouseRelease(root, 32, 222)
            console.log("h released", hh.hovered)
        }
    }
}
