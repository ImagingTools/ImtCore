import QtQuick

Item {
    Loader {
        id: loader
        onLoaded: {
            console.log("loaded", item.label, item.details.value, item.unknown === undefined)
            Qt.quit()
        }
    }
    Component.onCompleted: loader.setSource("Page.qml", { "label": "provided", "details.value": 7, "unknown": 42 })
}
