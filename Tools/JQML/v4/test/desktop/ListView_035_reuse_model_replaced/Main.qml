import QtQuick

// Another model: the delegates of a view with reuseItems are made anew, none of them is handed to a row of the new model. A delegate
// that kept what it was told once (`first`) would show it for another row.
Item {
    id: root
    width: 200
    height: 400

    ListModel { id: one; ListElement { name: "a" } ListElement { name: "b" } ListElement { name: "c" } }
    ListModel { id: two; ListElement { name: "A" } ListElement { name: "B" } ListElement { name: "C" } }

    ListView {
        id: list
        width: 200
        height: 200
        reuseItems: true
        model: one
        delegate: Item {
            id: row
            width: 200
            height: 20
            property string name: model.name
            property string first: ""
            Component.onCompleted: row.first = row.name
            ListView.onReused: console.log("reused", row.name)
        }
    }

    GridView {
        id: grid
        y: 200
        width: 200
        height: 200
        cellWidth: 50
        cellHeight: 20
        reuseItems: true
        model: one
        delegate: Item {
            id: cell
            width: 50
            height: 20
            property string name: model.name
            property string first: ""
            Component.onCompleted: cell.first = cell.name
            GridView.onReused: console.log("grid reused", cell.name)
        }
    }

    function show(title, view) {
        view.forceLayout()
        let parts = []
        for (let i = 0; i < view.count; i++) {
            let item = view.itemAtIndex(i)
            parts.push(item ? item.first + ":" + item.name : "-")
        }
        console.log(title, parts.join(" "))
    }

    Component.onCompleted: {
        root.show("list", list)
        root.show("grid", grid)

        list.model = two
        grid.model = two
        root.show("list replaced", list)
        root.show("grid replaced", grid)

        list.model = one
        grid.model = one
        root.show("list back", list)
        root.show("grid back", grid)

        list.model = null
        list.model = one
        grid.model = null
        grid.model = one
        root.show("list set again", list)
        root.show("grid set again", grid)
        Qt.quit()
    }
}
