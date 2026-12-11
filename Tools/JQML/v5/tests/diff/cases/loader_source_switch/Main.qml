import QtQuick

Item {
    Component { id: componentPage; Item { objectName: "component" } }
    Loader {
        id: loader
        sourceComponent: componentPage
    }
    Component.onCompleted: {
        console.log("initial", loader.item.objectName)
        loader.source = "Page.qml"
        console.log("source", loader.item.objectName, loader.sourceComponent === null)
        loader.sourceComponent = componentPage
        console.log("component", loader.item.objectName, String(loader.source) === "")
        Qt.quit()
    }
}
