import QtQuick

// A Repeater is a visual item in Qt: it is one of the children of its parent, before the delegates it makes there, and a Timer is
// not. A positioner and a layout of the children still leave it out, it has no size.
Item {
    id: root
    width: 200
    height: 200

    Rectangle { id: first; width: 10; height: 10 }

    Repeater {
        id: rep
        model: 2
        Rectangle { width: 20; height: 20 }
    }

    Timer { id: timer }

    Row {
        id: row
        y: 50
        spacing: 5
        Repeater {
            id: inRow
            model: 3
            Rectangle { width: 10; height: 10 }
        }
    }

    function names(item) {
        var out = []
        for (var i = 0; i < item.children.length; i++) {
            var c = item.children[i]
            out.push(c === first ? "first" : c === rep ? "rep" : c === inRow ? "inRow" : c === row ? "row" : c === timer || c === later ? "timer" : "item")
        }
        return out.join(" ")
    }

    Component.onCompleted: {
        console.log("root", root.children.length, names(root))
        console.log("row", row.children.length, names(row), row.width, row.children[3].x)
        console.log("repeater", rep.visible, rep.width, rep.height, rep.parent === root)
        rep.model = 3
        inRow.model = 1
        later.start()
    }

    Timer {
        id: later
        interval: 50
        onTriggered: {
            console.log("grown", root.children.length, names(root))
            console.log("shrunk", row.children.length, names(row), row.width)
            Qt.quit()
        }
    }
}
