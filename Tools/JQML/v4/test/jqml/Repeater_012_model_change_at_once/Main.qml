import QtQuick

// A Repeater makes its delegates again as soon as its model changes, whether a script assigns it or a binding of it follows a
// property: the next line already sees the new delegates (count, itemAt, the children of the parent, itemAdded / itemRemoved).
Item {
    id: root
    width: 200
    height: 200

    property int rows: 2
    property var log: []

    Row {
        id: assigned
        Repeater {
            id: rep
            model: 2
            Rectangle { width: 10; height: 10; property int row: index }
            onItemAdded: function(index, item) { root.log.push("+" + index) }
            onItemRemoved: function(index, item) { root.log.push("-" + index) }
        }
    }

    Column {
        id: bound
        Repeater {
            id: follows
            model: root.rows
            Rectangle { width: 10; height: 10 }
        }
    }

    Repeater {
        id: listed
        model: ["a", "b"]
        Item { property string name: modelData }
    }

    Component.onCompleted: {
        root.log = []
        rep.model = 4
        console.log("assigned", rep.count, rep.itemAt(3) !== null ? rep.itemAt(3).row : "none", assigned.children.length, root.log.join(" "))
        root.log = []
        rep.model = 1
        console.log("fewer", rep.count, rep.itemAt(1), assigned.children.length, root.log.join(" "))
        root.rows = 3
        console.log("bound", follows.count, bound.children.length)
        listed.model = ["x", "y", "z"]
        console.log("array", listed.count, listed.itemAt(2).name)
        rep.model = 0
        console.log("none", rep.count, assigned.children.length)
        Qt.quit()
    }
}
