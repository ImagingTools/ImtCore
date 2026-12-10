import QtQuick

// flow: GridView.FlowTopToBottom fills a column of cells before the next one and scrolls sideways: the content is as wide as
// the columns, the delegates move with the content when it scrolls (read in the coordinates of the view).
Item {
    width: 400
    height: 300

    GridView {
        id: grid
        width: 250
        height: 100
        cellWidth: 50
        cellHeight: 30
        flow: GridView.FlowTopToBottom
        model: 20
        delegate: Rectangle { width: 40; height: 20 }
    }

    function cell(i) {
        var it = grid.itemAtIndex(i)
        if (it === null)
            return "none"
        var p = it.mapToItem(grid, 0, 0)
        return p.x + "," + p.y
    }

    property int step: 0

    Timer {
        id: next
        interval: 50
        onTriggered: {
            if (step === 0) {
                console.log("enums", grid.flow === GridView.FlowTopToBottom, GridView.FlowLeftToRight, GridView.FlowTopToBottom)
                console.log("content", grid.contentWidth, grid.contentHeight, grid.contentX, grid.contentY)
                console.log("cells", cell(0), cell(1), cell(2), cell(3), cell(4), cell(5), cell(14))
                grid.contentX = 60
            } else if (step === 1) {
                console.log("scrolled", grid.contentX, grid.contentY, grid.atXBeginning, grid.atXEnd)
                console.log("cells", cell(3), cell(6), cell(9), cell(12), cell(19))
                grid.positionViewAtEnd()
            } else {
                console.log("end", grid.contentX, grid.atXEnd, cell(19))
                Qt.quit()
                return
            }
            step++
            next.start()
        }
    }

    Component.onCompleted: next.start()
}
