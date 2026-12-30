import QtQuick

Item {
    Loader {
        id: loader
        active: false
    }
    Component.onCompleted: {
        loader.setSource("Page.qml", { "label": "cached" })
        console.log("inactive", loader.status, loader.item === null)
        loader.source = "Next.qml"
        loader.active = true
        console.log("active", loader.item.label, loader.status)
        Qt.quit()
    }
}
