import QtQuick 2.15
Item {
    id: root
    width: 300; height: 400
    property int step: 0
    property int retries: 0
    function report(what) {
        var top = list.indexAt(10, list.contentY + list.height - 1)
        var item = list.itemAtIndex(top)
        console.log(what, "contentY", Math.round(list.contentY), "originY", Math.round(list.originY), "contentHeight", Math.round(list.contentHeight),
                    "top", top, "topY", item ? Math.round(item.y) : "none", "count", list.count)
    }
    ListView {
        id: list
        anchors.fill: parent
        verticalLayoutDirection: ListView.BottomToTop
        spacing: 2
        model: 300
        delegate: Item { width: 300; height: 10 + (index * 37) % 41 }
    }
    Timer {
        id: steps
        interval: 150; repeat: true; running: true
        onTriggered: {
            // The cache fills on a later frame. Wait for the outermost delegates
            // of each range before sampling the estimated height and origin.
            var first = [0, 146, 239, 105, 0, 277][root.step]
            var last = [22, 168, 262, 134, 12, 299][root.step]
            var buffered = !!list.itemAtIndex(first) && !!list.itemAtIndex(last)
            if (!buffered && ++root.retries < 10) return
            console.log("buffer", first, last, buffered)
            root.retries = 0
            root.step++
            if (root.step === 1) { root.report("start"); list.contentY = -5400 }
            else if (root.step === 2) { root.report("jumped"); list.positionViewAtIndex(250, ListView.Beginning) }
            else if (root.step === 3) { root.report("at 250"); list.positionViewAtIndex(120, ListView.Center) }
            else if (root.step === 4) { root.report("at 120 center"); list.positionViewAtBeginning() }
            else if (root.step === 5) { root.report("beginning"); list.positionViewAtEnd() }
            else {
                steps.stop()
                root.report("end")
                Qt.quit()
            }
        }
    }
}
