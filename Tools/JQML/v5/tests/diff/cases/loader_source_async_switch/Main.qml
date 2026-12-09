import QtQuick
Item {
    Component { id: page; Item { objectName: "component" } }
    Loader { id: loader; sourceComponent: page; asynchronous: true }
    Component.onCompleted: {
        console.log("initial", loader.item.objectName, Boolean(loader.sourceComponent))
        loader.source = "Page.qml"
        console.log("switch", loader.status, loader.item && loader.item.objectName)
        Qt.callLater(function() {
            console.log("after", loader.status, loader.item && loader.item.objectName)
            loader.sourceComponent = page
            console.log("back", String(loader.source).length > 0, loader.item.objectName)
            Qt.quit()
        })
    }
}
