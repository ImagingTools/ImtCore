import QtQuick

Item {
    Loader {
        id: loader
        source: "MissingPage.qml"
        onStatusChanged: console.log("status", status)
    }
    Component.onCompleted: {
        console.log("root", loader.status)
        Qt.quit()
    }
}
