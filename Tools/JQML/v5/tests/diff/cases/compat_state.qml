import QtQuick

Item {
    id: root
    width: 200
    height: 100
    Item { id: host; x: 25 }
    Item { id: inner; x: 8; y: 3 }
    Item { id: marker; width: 14; anchors.left: root.left }
    states: State {
        name: "open"
        ParentChange { target: inner; parent: host; x: 42; y: 17 }
        AnchorChanges { target: marker; anchors.left: undefined; anchors.right: root.right }
    }
    transitions: Transition {
        ParentAnimation {
            target: inner
            NumberAnimation { properties: "x,y"; duration: 0 }
        }
        AnchorAnimation { duration: 0 }
    }
    function report(label) {
        console.log(label, inner.parent === root, inner.x, inner.y, marker.x, marker.width)
    }
    Component.onCompleted: {
        root.report("before")
        root.state = "open"
        root.report("open")
        root.width = 230
        root.report("resized")
        root.state = ""
        root.report("back")
        Qt.quit()
    }
}
