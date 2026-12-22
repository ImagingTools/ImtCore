import QtQuick

Item {
    id: root
    width: 400
    height: 300
    property int created: 0
    property int stage: 0
    property var selectedItem

    GridView {
        id: grid
        anchors.fill: parent
        cellWidth: 100
        cellHeight: 40
        cacheBuffer: 0
        model: 500
        delegate: Item {
            width: 100
            height: 40
            property int rowIndex: index
            Component.onCompleted: root.created++
        }
    }

    Timer {
        repeat: true
        running: true
        interval: 60
        onTriggered: {
            if (root.stage === 0) {
                root.selectedItem = grid.currentItem
                console.log("initial", grid.count, root.created, grid.itemAtIndex(0) === root.selectedItem, !grid.itemAtIndex(400))
                grid.contentY = 4000
            } else if (root.stage === 1) {
                console.log("scroll", grid.itemAtIndex(400).rowIndex, grid.indexAt(0, 4000), !grid.itemAtIndex(0), grid.currentItem === root.selectedItem, root.created < 100)
                grid.contentY = 0
            } else {
                console.log("return", grid.itemAtIndex(0) === root.selectedItem, !grid.itemAtIndex(400))
                Qt.quit()
            }
            root.stage++
        }
    }
}
