import QtQuick 2.15
// A view keeps a copy of a JS model (QVariant): a new array with the same objects, written since, is another model and
// the delegates are made again; an array equal to the copy is no change and they stay. A calendar of IotPlatform wrote
// the readings into the days of its month and set the month again: its cells kept the days without readings.
Item {
    id: root
    width: 400; height: 300
    property int made: 0
    property var month: ({ name: "October", days: [{ day: 1 }, { day: 2 }] })
    function report(what) {
        let texts = []
        for (let i = 0; i < repeater.count; i++) texts.push(repeater.itemAt(i).text)
        let cells = []
        for (let i = 0; i < list.count; i++) cells.push(list.itemAtIndex(i) ? list.itemAtIndex(i).text : "none")
        let grid = []
        for (let i = 0; i < gridView.count; i++) grid.push(gridView.itemAtIndex(i) ? gridView.itemAtIndex(i).text : "none")
        console.log(what, "made", root.made, "repeater", texts.join(","), "list", cells.join(","), "grid", grid.join(","))
    }
    Column {
        Repeater {
            id: repeater
            model: root.month.days
            delegate: Text { text: modelData.day + ":" + (modelData.readings || "-"); Component.onCompleted: root.made++ }
        }
    }
    ListView {
        id: list
        x: 200; width: 200; height: 100
        model: [root.month]
        delegate: Text { text: modelData.name + ":" + modelData.days.map(d => d.readings || "-").join("/"); Component.onCompleted: root.made++ }
    }
    GridView {
        id: gridView
        y: 150; width: 200; height: 100
        cellWidth: 100; cellHeight: 30
        model: root.month.days
        delegate: Text { text: modelData.day + ":" + (modelData.readings || "-"); Component.onCompleted: root.made++ }
    }
    Timer {
        interval: 50; repeat: true; running: true
        property int step: 0
        onTriggered: {
            step++
            if (step === 1) {
                root.report("start")
                // the same content again: no change
                repeater.model = root.month.days.slice()
                list.model = [root.month]
                gridView.model = root.month.days.slice()
            } else if (step === 2) {
                root.report("equal")
                // the readings written into the days, the same objects set again in a new array
                let days = root.month.days
                days[0].readings = 297
                days[1].readings = 298
                repeater.model = days.slice()
                list.model = [root.month]
                gridView.model = days.slice()
            } else if (step === 3) {
                root.report("written")
                Qt.quit()
            }
        }
    }
}
