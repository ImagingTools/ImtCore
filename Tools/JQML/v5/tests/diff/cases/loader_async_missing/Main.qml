import QtQuick

Item {
    Loader {
        id: loader
        asynchronous: true
        source: "MissingPage.qml"
        onStatusChanged: console.log("status", status)
    }
    Component.onCompleted: {
        console.log("root", loader.status)
        Qt.callLater(function() {
            console.log("later", loader.status)
            Qt.quit()
        })
    }
}
