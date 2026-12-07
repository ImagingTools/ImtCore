import QtQuick
import QtTest

// HoverHandler beyond the basics (pointer_handlers.qml): the point while a button is held, an item that moves under a
// pointer that stands still, a parent hidden or disabled, a handler disabled, acceptedModifiers, nested handlers and
// blocking, a MouseArea with hover above, a handler made under the pointer, disabled items (Qt 6.12 delivers hover
// into them), the edges (QQuickItem::contains: right and bottom are outside), the signals and their order. Not here: a
// handler given another parent under the pointer stays hovered in Qt 6.12 even after the pointer leaves (V5Optimization §6)
Item {
    id: root
    width: 400; height: 300

    property int outerPoints: 0
    function p(h){ return h.point.position.x + "," + h.point.position.y + " s" + h.point.scenePosition.x + "," + h.point.scenePosition.y }

    Rectangle {
        id: outer
        x: 10; y: 10; width: 180; height: 120
        HoverHandler {
            id: outerH
            onHoveredChanged: console.log("outer hovered", hovered, root.p(outerH), "active", active)
            onActiveChanged: console.log("outer active", active)
            onPointChanged: outerPoints++
            onGrabChanged: (transition, point) => console.log("outer grab", transition)
        }
        Rectangle {
            id: inner
            x: 20; y: 20; width: 60; height: 40
            HoverHandler {
                id: innerH
                onHoveredChanged: console.log("inner hovered", hovered, root.p(innerH))
            }
        }
        Rectangle {
            id: blockingItem
            x: 100; y: 20; width: 60; height: 40
            HoverHandler {
                id: blockingH
                blocking: true
                onHoveredChanged: console.log("blocking hovered", hovered)
            }
        }
        Rectangle {
            id: areaItem
            x: 20; y: 70; width: 60; height: 40
            MouseArea {
                id: area
                anchors.fill: parent
                hoverEnabled: true
                onContainsMouseChanged: console.log("area containsMouse", containsMouse)
            }
        }
    }

    Rectangle {
        id: below
        x: 220; y: 10; width: 100; height: 100
        HoverHandler { id: belowH; onHoveredChanged: console.log("below hovered", hovered) }
    }
    Rectangle {
        id: cover
        x: 220; y: 10; width: 50; height: 50
        // takes no hover and has no handler: the item below is hovered through it
    }
    Rectangle {
        id: coverArea
        x: 270; y: 60; width: 50; height: 50
        MouseArea { anchors.fill: parent; hoverEnabled: true }
    }

    Rectangle {
        id: mover
        x: 10; y: 200; width: 50; height: 50
        HoverHandler { id: moverH; onHoveredChanged: console.log("mover hovered", hovered, root.p(moverH)) }
    }

    Rectangle {
        id: mod
        x: 100; y: 200; width: 50; height: 50
        HoverHandler {
            id: modH
            acceptedModifiers: Qt.ShiftModifier
            onHoveredChanged: console.log("mod hovered", hovered)
        }
    }

    Rectangle {
        id: hostB
        x: 300; y: 200; width: 50; height: 50
    }

    TestCase {
        name: "HoverHandlerFull"
        when: windowShown

        function test_1_nested() {
            mouseMove(root, 395, 295)
            mouseMove(root, 15, 15)
            console.log("outer only", outerH.hovered, innerH.hovered)
            mouseMove(root, 50, 50)
            console.log("inner", outerH.hovered, innerH.hovered, root.p(outerH), root.p(innerH))
            mouseMove(root, 130, 50)
            console.log("blocking", outerH.hovered, innerH.hovered, blockingH.hovered)
            mouseMove(root, 50, 100)
            console.log("area", outerH.hovered, area.containsMouse)
            mouseMove(root, 395, 295)
            console.log("away", outerH.hovered, innerH.hovered, blockingH.hovered, area.containsMouse)
        }

        function test_2_cover() {
            mouseMove(root, 230, 20)
            console.log("through cover", belowH.hovered)
            mouseMove(root, 300, 90)
            console.log("under area", belowH.hovered)
            mouseMove(root, 300, 30)
            console.log("bare", belowH.hovered)
            mouseMove(root, 395, 295)
        }

        function test_3_pressed() {
            mouseMove(root, 50, 50)
            mousePress(root, 50, 50)
            console.log("pressed", innerH.hovered, innerH.point.pressedButtons)
            mouseMove(root, 60, 55, -1, Qt.LeftButton)
            console.log("drag inside", innerH.hovered, root.p(innerH), innerH.point.pressedButtons)
            mouseMove(root, 150, 100, -1, Qt.LeftButton)
            console.log("drag out", innerH.hovered, outerH.hovered)
            mouseMove(root, 395, 295, -1, Qt.LeftButton)
            console.log("drag away", innerH.hovered, outerH.hovered)
            mouseRelease(root, 395, 295)
            console.log("released", innerH.hovered, outerH.hovered)
        }

        // what Qt redelivers with the next frame (flushFrameSynchronousEvents) is checked after a move of the pointer;
        // right after the change nothing is delivered yet
        function test_4_moving_item() {
            mouseMove(root, 30, 220)
            console.log("on mover", moverH.hovered)
            mover.x = 100
            console.log("mover went away now", moverH.hovered)
            mouseMove(root, 31, 221)
            console.log("mover went away moved", moverH.hovered)
            mover.x = 10
            mouseMove(root, 30, 220)
            console.log("mover came back moved", moverH.hovered, root.p(moverH))
            mouseMove(root, 395, 295)
        }

        function test_5_hidden_disabled() {
            mouseMove(root, 30, 220)
            mover.visible = false
            console.log("hidden now", moverH.hovered)
            mouseMove(root, 31, 221)
            console.log("hidden moved", moverH.hovered)
            mover.visible = true
            console.log("shown now", moverH.hovered)
            mouseMove(root, 30, 220)
            console.log("shown moved", moverH.hovered)
            mover.enabled = false
            console.log("disabled item now", moverH.hovered)
            mouseMove(root, 31, 221)
            console.log("disabled item moved", moverH.hovered)
            mouseMove(root, 395, 295)
            mouseMove(root, 30, 220)
            console.log("disabled item entered", moverH.hovered)
            mover.enabled = true
            mouseMove(root, 31, 221)
            console.log("enabled item", moverH.hovered)
            moverH.enabled = false
            console.log("handler disabled now", moverH.hovered)
            mouseMove(root, 30, 220)
            console.log("handler disabled moved", moverH.hovered)
            moverH.enabled = true
            console.log("handler enabled now", moverH.hovered)
            mouseMove(root, 31, 221)
            console.log("handler enabled moved", moverH.hovered)
            mouseMove(root, 395, 295)
        }

        function test_6_modifiers() {
            mouseMove(root, 120, 220)
            console.log("no shift", modH.hovered)
            mouseMove(root, 121, 221, -1, Qt.NoButton, Qt.ShiftModifier)
            console.log("shift", modH.hovered, modH.point.modifiers === Qt.ShiftModifier)
            mouseMove(root, 122, 222)
            console.log("shift released", modH.hovered)
            mouseMove(root, 395, 295)
        }

        function test_8_created_under_pointer() {
            mouseMove(root, 320, 220)
            let h = Qt.createQmlObject('import QtQuick; HoverHandler { onHoveredChanged: console.log("made hovered", hovered) }', hostB)
            console.log("made now", h.hovered)
            mouseMove(root, 321, 221)
            console.log("made moved", h.hovered)
            h.destroy()
            wait(0)
            mouseMove(root, 395, 295)
        }

        function test_9_edges() {
            mouseMove(root, 10, 200)
            console.log("left edge", moverH.hovered)
            mouseMove(root, 60, 220)
            console.log("right edge", moverH.hovered)
            mouseMove(root, 59, 249)
            console.log("inside corner", moverH.hovered)
            mouseMove(root, 59, 250)
            console.log("bottom edge", moverH.hovered)
            mouseMove(root, 395, 295)
        }
    }
}
