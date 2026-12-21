import QtQuick

Item {
    Loader {
        id: loader
        asynchronous: true
        source: "Page.qml"
        onStatusChanged: console.log("status", status, progress)
    }
    Component.onCompleted: {
        console.log("root completed", loader.status, loader.progress)
        Qt.callLater(function() {
            console.log("later", loader.status)
            Qt.quit()
        })
    }
}
