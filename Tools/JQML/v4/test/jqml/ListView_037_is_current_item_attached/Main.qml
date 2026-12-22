import QtQuick

// A delegate reads ListView.isCurrentItem / GridView.isCurrentItem and ListView.view / GridView.view; they follow currentIndex.
Item {
    width: 400
    height: 300

    ListView {
        id: list
        width: 100
        height: 100
        model: 3
        currentIndex: 1
        delegate: Item {
            width: 100
            height: 20
            property bool current: ListView.isCurrentItem
            property bool sameView: ListView.view === list
        }
    }

    GridView {
        id: grid
        x: 150
        width: 100
        height: 100
        cellWidth: 50
        cellHeight: 50
        model: 3
        delegate: Item {
            width: 50
            height: 50
            property bool current: GridView.isCurrentItem
            property bool sameView: GridView.view === grid
        }
    }

    function flags(view) {
        var out = []
        for (var i = 0; i < 3; i++) {
            var it = view.itemAtIndex(i)
            out.push(it === null ? "none" : (it.current ? "C" : "-") + (it.sameView ? "v" : "?"))
        }
        return out.join(" ")
    }

    property int step: 0

    Timer {
        id: next
        interval: 50
        onTriggered: {
            if (step === 0) {
                console.log("list", flags(list), "grid", flags(grid))
                list.currentIndex = 2
                grid.currentIndex = 1
            } else {
                console.log("list", flags(list), "grid", flags(grid))
                Qt.quit()
                return
            }
            step++
            next.start()
        }
    }

    Component.onCompleted: next.start()
}
