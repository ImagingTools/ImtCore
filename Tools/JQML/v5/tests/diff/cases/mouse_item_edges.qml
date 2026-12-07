import QtQuick
import QtTest

// QQuickItem::contains (Qt 6): the right and the bottom edge are outside the item for hover and press; a
// HoverHandler with a margin has its edges inside (parentContains); TestCase rounds the point (toPoint)
Item {
    id: root
    width: 200; height: 200
    MouseArea { id: m; x: 10; y: 10; width: 50; height: 50; hoverEnabled: true; onPressed: console.log("pressed", mouse.x, mouse.y) }
    Rectangle { id: r; x: 100; y: 10; width: 50; height: 50; HoverHandler { id: h } HoverHandler { id: hm; margin: 2 } }
    TestCase {
        name: "Edge"
        when: windowShown
        function test_a() {
            mouseMove(root, 60, 30); console.log("hover x=w", m.containsMouse)
            mouseMove(root, 59.5, 30); console.log("hover x=w-0.5", m.containsMouse)
            mouseMove(root, 10, 10); console.log("hover 0,0", m.containsMouse)
            mouseClick(root, 60, 30); console.log("click x=w done")
            mouseClick(root, 30, 60); console.log("click y=h done")
            mouseMove(root, 150, 30); console.log("handler x=w", h.hovered, hm.hovered)
            mouseMove(root, 152, 30); console.log("handler x=w+m", h.hovered, hm.hovered)
            mouseMove(root, 98, 30); console.log("handler x=-m", h.hovered, hm.hovered)
        }
    }
}
