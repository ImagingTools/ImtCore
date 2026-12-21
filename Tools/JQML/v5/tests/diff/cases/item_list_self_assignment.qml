import QtQuick
Item {
    Item {
        id: target
        Item { objectName: "first" }
        Item { objectName: "second" }
        QtObject { objectName: "resource" }
    }
    Component.onCompleted: {
        target.children = target.children
        console.log("children", target.children.length, target.children[0].objectName)
        target.resources = target.resources
        console.log("resources", target.resources.length, target.resources[0].objectName)
        target.data = target.data
        console.log("data", target.data.length, target.data.map(function(entry) { return entry.objectName }).join(","))
        Qt.quit()
    }
}
