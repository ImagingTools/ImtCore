import QtQuick

Item {
    id: root
    property var component
    Component.onCompleted: {
        component = Qt.createComponent("Page.qml", Component.Asynchronous)
        console.log("created", component.status)
        component.statusChanged.connect(function() {
            console.log("status", component.status)
            if (component.status === Component.Ready) {
                let item = component.createObject(root)
                console.log("object", item.value)
                Qt.quit()
            }
        })
        Qt.callLater(function() { console.log("later", component.status) })
    }
}
