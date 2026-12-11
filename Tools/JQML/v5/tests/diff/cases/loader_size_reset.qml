import QtQuick

Item {
    Loader {
        id: loader
        sourceComponent: Item { width: 80; height: 40 }
    }
    Component.onCompleted: {
        console.log("initial", loader.width, loader.implicitWidth, loader.item.width)
        loader.width = 120
        console.log("explicit", loader.width, loader.implicitWidth, loader.item.width)
        loader.item.width = 60
        console.log("item", loader.width, loader.implicitWidth, loader.item.width)
        loader.width = undefined
        console.log("reset", loader.width, loader.implicitWidth, loader.item.width)
        loader.height = 90
        loader.item.height = 25
        console.log("explicit height", loader.height, loader.implicitHeight, loader.item.height)
        loader.height = undefined
        console.log("reset height", loader.height, loader.implicitHeight, loader.item.height)
        loader.active = false
        console.log("inactive", loader.width, loader.implicitWidth, loader.item === null)
        loader.active = true
        console.log("active", loader.width, loader.implicitWidth, loader.item.width)
        Qt.quit()
    }
}
