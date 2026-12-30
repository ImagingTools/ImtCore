import QtQuick

Item {
    Loader {
        id: loader
        source: "Page.qml"
        onStatusChanged: console.log("status", status)
        onLoaded: console.log("loaded", status)
    }
    Component.onCompleted: {
        console.log("root", loader.status)
        Qt.quit()
    }
}
