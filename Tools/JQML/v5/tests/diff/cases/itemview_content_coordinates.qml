import QtQuick

// The x and y of a delegate of a ListView or a GridView are in the coordinates of the content: they stay when the view scrolls
// (mapToItem gives the place in the view). indexAt(x, y) and itemAt(x, y) take a point of the content and find the delegate there,
// -1 / null where there is none (a GridView finds the cell, a ListView the delegate). Only points in the view are probed: Qt also
// finds the delegates it keeps built past the view.
Item {
    width: 400
    height: 400

    ListView {
        id: list
        width: 100
        height: 100
        model: 50
        delegate: Rectangle { width: 100; height: 20; property int row: index }
    }

    ListView {
        id: wide
        y: 110
        width: 100
        height: 60
        contentWidth: 300
        model: 20
        delegate: Rectangle { width: 300; height: 20 }
    }

    ListView {
        id: across
        y: 180
        width: 120
        height: 30
        orientation: ListView.Horizontal
        spacing: 5
        model: 30
        delegate: Rectangle { width: 25; height: 30 }
    }

    GridView {
        id: grid
        x: 150
        width: 100
        height: 90
        cellWidth: 50
        cellHeight: 30
        model: 40
        delegate: Rectangle { width: 40; height: 20 }
    }

    GridView {
        id: sideways
        x: 150
        y: 110
        width: 150
        height: 60
        cellWidth: 50
        cellHeight: 30
        flow: GridView.FlowTopToBottom
        model: 40
        delegate: Rectangle { width: 40; height: 20 }
    }

    function at(view, i) {
        var it = view.itemAtIndex(i)
        if (it === null)
            return "none"
        var p = it.mapToItem(view, 0, 0)
        return it.x + "," + it.y + "/" + p.x + "," + p.y
    }

    function found(view, x, y) {
        var it = view.itemAt(x, y)
        return view.indexAt(x, y) + ":" + (it === null ? "null" : it === view.itemAtIndex(view.indexAt(x, y)))
    }

    property int step: 0

    Timer {
        id: next
        interval: 50
        onTriggered: {
            if (step === 0) {
                console.log("list", at(list, 0), at(list, 3), found(list, 10, 65), found(list, 10, 99), found(list, 150, 10))
                console.log("grid", at(grid, 0), at(grid, 3), found(grid, 60, 40), found(grid, 45, 40), found(grid, 99, 89))
                list.contentY = 100
                wide.contentX = 50
                wide.contentY = 40
                across.contentX = 60
                grid.contentY = 60
                sideways.contentX = 100
                console.log("right after scrolling", list.itemAtIndex(6).y, grid.itemAtIndex(7).y)
            } else if (step === 1) {
                console.log("list", at(list, 5), at(list, 6), found(list, 10, 125), found(list, 10, 100), found(list, 10, 199))
                console.log("wide", at(wide, 2), at(wide, 3), found(wide, 200, 50))
                console.log("across", at(across, 2), at(across, 3), found(across, 70, 10), found(across, 77, 10))
                console.log("grid", at(grid, 4), at(grid, 7), found(grid, 60, 75), found(grid, 10, 60))
                console.log("sideways", at(sideways, 6), at(sideways, 7), found(sideways, 110, 40), found(sideways, 249, 59))
                list.positionViewAtEnd()
            } else {
                console.log("end", list.contentY, at(list, 49), found(list, 10, 985))
                Qt.quit()
                return
            }
            step++
            next.start()
        }
    }

    Component.onCompleted: next.start()
}
