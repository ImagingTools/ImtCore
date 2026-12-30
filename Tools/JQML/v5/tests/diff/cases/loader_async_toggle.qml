import QtQuick

Item {
    Loader {
        id: loader
        asynchronous: true
        sourceComponent: Component {
            Item {
                Component.onCompleted: console.log("page completed")
            }
        }
        onStatusChanged: console.log("status", status)
    }
    Component.onCompleted: {
        console.log("before toggle", loader.status)
        loader.asynchronous = false
        console.log("after toggle", loader.status, loader.item !== null)
        Qt.quit()
    }
}
