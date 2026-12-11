import QtQuick

Item {
    Loader {
        id: loader
        asynchronous: true
        onLoaded: {
            console.log("loaded", item.label, item.details.value)
            Qt.quit()
        }
    }
    Component.onCompleted: loader.setSource("Page.qml", { "label": "provided", "details.value": 7 })
}
