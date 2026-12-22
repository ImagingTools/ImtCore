import QtQuick

Item {
    id: root
    property int step: 0
    Component { id: page; Item { objectName: "component" } }
    Loader {
        id: loader
        sourceComponent: page
        asynchronous: true
        onLoaded: {
            console.log("loaded", loader.item.objectName, Boolean(loader.sourceComponent))
            root.step++
            if (root.step === 1) Qt.callLater(root.loadFile)
            else if (root.step === 2) Qt.callLater(root.loadComponent)
            else Qt.quit()
        }
    }
    function loadFile() {
        loader.source = "Page.qml"
        console.log("switch", loader.status, loader.item === null)
    }
    function loadComponent() {
        loader.sourceComponent = page
        console.log("back", String(loader.source).length > 0)
    }
}
