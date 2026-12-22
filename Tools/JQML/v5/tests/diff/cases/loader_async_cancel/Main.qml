import QtQuick

Item {
    Loader {
        id: loader
        asynchronous: true
        source: "Page.qml"
        onStatusChanged: console.log("status", status)
    }
    Component.onCompleted: {
        loader.source = "Next.qml"
        loader.active = false
        console.log("cancelled", loader.status, loader.item === null)
        Qt.callLater(function() { Qt.quit() })
    }
}
