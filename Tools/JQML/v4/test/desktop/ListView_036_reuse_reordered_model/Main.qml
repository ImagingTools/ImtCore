import QtQuick

// The model of a view with reuseItems is replaced by the same rows in another order, the way a list is reloaded after a row was
// moved: what a delegate remembered of its row is still true of the row it shows.
Item {
    id: root
    width: 200
    height: 400

    ListModel { id: one }
    ListModel { id: two }

    ListView {
        id: list
        width: 200
        height: 200
        reuseItems: true
        delegate: Item {
            id: row
            width: 200
            height: 20
            property string name: model.name
            property string first: ""
            Component.onCompleted: row.first = row.name
        }
    }

    function fill(target, names) {
        target.clear()
        for (var i = 0; i < names.length; i++) target.append({ name: names[i] })
    }

    function dump(title) {
        list.forceLayout()
        var out = []
        for (var i = 0; i < list.count; i++) {
            var item = list.itemAtIndex(i)
            out.push(item.name + "/" + item.first)
        }
        console.log(title, out.join(" "))
    }

    property int step: 0

    Timer {
        interval: 50
        repeat: true
        running: true
        onTriggered: {
            root.step++
            if (root.step === 1) {
                root.dump("shown")
                root.fill(two, ["d", "a", "b", "c"])
                list.model = null
                list.model = two
            } else if (root.step === 2) {
                root.dump("moved up")
                root.fill(one, ["a", "d", "c", "b"])
                list.model = one
            } else if (root.step === 3) {
                root.dump("moved again")
                Qt.quit()
            }
        }
    }

    Component.onCompleted: {
        root.fill(one, ["a", "b", "c", "d"])
        list.model = one
    }
}
