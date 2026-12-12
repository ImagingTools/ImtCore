import QtQuick

Item {
    id: root
    property int directChanges: 0
    property int aliasChanges: 0

    Item {
        id: direct
        onChildrenChanged: root.directChanges++
        Item {}
        Item {}
    }
    Item {
        id: holder
        onChildrenChanged: root.aliasChanges++
    }
    property alias content: holder.data
    content: [Item {}, Item {}]
    Component { id: factory; Item {} }

    Component.onCompleted: {
        console.log("initial children", root.directChanges, root.aliasChanges,
                    direct.children.length, holder.children.length)
        factory.createObject(holder)
        console.log("runtime child", root.aliasChanges, holder.children.length)
        Qt.quit()
    }
}
