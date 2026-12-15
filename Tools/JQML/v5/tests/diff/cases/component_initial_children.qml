import QtQuick
Item {
    id: root
    Item { id: child }
    Component { id: factory; Item {} }
    Component.onCompleted: {
        var obj = factory.createObject(root, { children: [child] })
        console.log("created", !!obj, obj && obj.children.length, child.parent === obj)
        Qt.quit()
    }
}
