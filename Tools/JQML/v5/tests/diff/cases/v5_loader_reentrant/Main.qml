import QtQuick

Item {
    id: root
    Loader { id: loader; sourceComponent: first }
    Component { id: first; Item { Component.onCompleted: loader.sourceComponent = second } }
    Component { id: second; Item { objectName: "second" } }
    Component.onCompleted: Qt.callLater(function() {
        console.log("loader", loader.item.objectName, loader.status)
        Qt.quit()
    })
}
