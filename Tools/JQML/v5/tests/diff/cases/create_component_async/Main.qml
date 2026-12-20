import QtQuick

Item {
    id: root
    property var component
    property bool checkedLater: false
    property bool ready: false
    property bool consistent: false
    function finish() {
        if (checkedLater && ready) {
            console.log("consistent at callLater", consistent)
            Qt.quit()
        }
    }
    Component.onCompleted: {
        component = Qt.createComponent("Page.qml", Component.Asynchronous)
        console.log("created", component.status)
        component.statusChanged.connect(function() {
            console.log("status", component.status)
            if (component.status === Component.Ready) {
                let item = component.createObject(root)
                console.log("object", item.value)
                root.ready = true
                root.finish()
            }
        })
        // A local file may finish loading on either side of the queued call.
        Qt.callLater(function() {
            root.consistent = component.status === (root.ready ? Component.Ready : Component.Loading)
            root.checkedLater = true
            root.finish()
        })
    }
}
