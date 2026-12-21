import QtQuick

Item {
    id: root
    Item {
        id: holder
        property alias childList: holder.children
        property alias resourceList: holder.resources
    }
    Component.onCompleted: {
        var child = Qt.createQmlObject('import QtQuick; Item { objectName: "child" }', root)
        var resource = Qt.createQmlObject('import QtQml; QtObject { objectName: "resource" }', root)
        holder.childList.push(child)
        holder.resourceList.push(resource)
        console.log('lists', holder.children.length, holder.resources.length, holder.data.length, holder.data.map(function(x){ return x.objectName }).join(','), child.parent === holder)
        Qt.quit()
    }
}
