import QtQuick

Item {
    Loader {
        id: loader
        onLoaded: {
            console.log("loaded", item.value, item.animationRunning)
            Qt.quit()
        }
    }
    Component.onCompleted: loader.setSource("Page.qml", { "value": 5 })
}
