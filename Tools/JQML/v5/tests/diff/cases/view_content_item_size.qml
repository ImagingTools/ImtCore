import QtQuick 2.15
// The content item of a view across its flow has the contentWidth (contentHeight) set, or follows the view when it is -1,
// as a Flickable's (QQuickFlickable::setContentWidth). A delegate as wide as its parent (the content item) is then as
// wide as the content: the imtcontrols Table scrolled sideways (isFlickable) clipped its rows to the width of the view.
Item {
    id: root
    width: 400; height: 300
    property int step: 0
    function report(what) {
        console.log(what,
            "list", list.contentWidth, list.contentHeight, "item", list.contentItem.width, list.contentItem.height,
            "row", list.itemAtIndex(0) ? list.itemAtIndex(0).width : "none",
            "flow", flow.contentWidth, flow.contentHeight, "item", flow.contentItem.width, flow.contentItem.height,
            "grid", grid.contentWidth, grid.contentHeight, "item", grid.contentItem.width, grid.contentItem.height,
            "cell", grid.itemAtIndex(0) ? grid.itemAtIndex(0).width : "none")
    }
    ListView {
        id: list
        width: 200; height: 100
        clip: true
        contentWidth: 600
        model: 5
        delegate: Rectangle { width: parent ? parent.width : 0; height: 30; clip: true }
    }
    ListView {
        id: flow
        y: 100
        width: 200; height: 100
        orientation: ListView.Horizontal
        model: 5
        delegate: Rectangle { width: 50; height: 30 }
    }
    GridView {
        id: grid
        y: 200
        width: 200; height: 100
        cellWidth: 50; cellHeight: 30
        contentWidth: 500
        model: 10
        delegate: Rectangle { width: parent ? parent.width / 10 : 0; height: 30 }
    }
    Timer {
        interval: 50; repeat: true; running: true
        onTriggered: {
            root.step++
            if (root.step === 1) { root.report("start") ; list.contentWidth = 800; grid.contentWidth = 700 }
            else if (root.step === 2) { root.report("wider"); list.contentWidth = -1; grid.contentWidth = -1 }
            else if (root.step === 3) { root.report("reset"); list.width = 250; flow.contentHeight = 400 }
            else if (root.step === 4) { root.report("resized"); flow.orientation = ListView.Vertical; list.contentWidth = 900 }
            else if (root.step === 5) { root.report("vertical"); flow.orientation = ListView.Horizontal; flow.contentHeight = 250 }
            else if (root.step === 6) { root.report("horizontal"); grid.contentWidth = 600; grid.flow = GridView.FlowTopToBottom }
            else { root.report("grid flow"); Qt.quit() }
        }
    }
}
