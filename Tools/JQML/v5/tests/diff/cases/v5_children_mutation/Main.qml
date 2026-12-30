import QtQuick

Item {
    id: root
    Item {
        id: host
        Item { id: first }
        Item { id: second }
    }
    Component.onCompleted: {
        var children = host.children
        children.length = 1
        console.log("length", children.length, first.parent === host, second.parent === host)
        children.pop()
        console.log("pop", children.length, first.parent === host)
        Qt.quit()
    }
}
