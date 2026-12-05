import QtQuick
import QtQuick.Controls
import QtTest

// Hover of disabled items (Qt 6.12): a disabled Button and a Button in a disabled item are hovered; a MouseArea
// with enabled: false (not Item.enabled) takes no hover and does not hide the area below
Item {
    id: root
    width: 400; height: 300
    Button { id: b; x: 10; y: 10; width: 100; height: 40; text: "b"; enabled: false; hoverEnabled: true; onHoveredChanged: console.log("   [b hovered", hovered + "]") }
    Item {
        id: p
        x: 150; y: 10; width: 120; height: 60
        enabled: false
        Button { id: c; x: 10; y: 10; width: 100; height: 40; text: "c"; hoverEnabled: true; onHoveredChanged: console.log("   [c hovered", hovered + "]") }
    }
    MouseArea {
        id: ma
        x: 10; y: 100; width: 100; height: 50
        enabled: false
        hoverEnabled: true
        onContainsMouseChanged: console.log("   [ma contains", containsMouse + "]")
        onEntered: console.log("   [ma entered]")
        onPositionChanged: console.log("   [ma position]")
    }
    Rectangle {
        id: low
        x: 150; y: 100; width: 100; height: 100
        MouseArea { id: lowMa; anchors.fill: parent; hoverEnabled: true; onContainsMouseChanged: console.log("   [low contains", containsMouse + "]") }
        MouseArea { id: topDisabled; x: 0; y: 0; width: 50; height: 50; hoverEnabled: true; enabled: false; onContainsMouseChanged: console.log("   [topDisabled contains", containsMouse + "]") }
    }
    TestCase {
        name: "Controls"
        when: windowShown
        function test_a() {
            mouseMove(root, 395, 295)
            mouseMove(root, 50, 30)
            console.log("disabled button", b.hovered)
            mouseMove(root, 200, 30)
            console.log("button in disabled", c.hovered)
            mouseMove(root, 50, 120)
            console.log("disabled area", ma.containsMouse)
            mouseMove(root, 160, 110)
            console.log("over disabled top area", topDisabled.containsMouse, lowMa.containsMouse)
            mouseMove(root, 230, 180)
            console.log("low only", topDisabled.containsMouse, lowMa.containsMouse)
            mouseMove(root, 395, 295)
        }
    }
}
