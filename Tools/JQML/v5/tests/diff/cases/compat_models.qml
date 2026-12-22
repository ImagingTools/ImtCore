import QtQuick
import QtQml.Models

Item {
    id: root
    ListModel {
        id: rows
        ListElement { label: "a" }
        ListElement { label: "b" }
        ListElement { label: "c" }
    }
    DelegateModel {
        id: visual
        model: rows
        groups: DelegateModelGroup { id: selected; name: "selected" }
        delegate: Item { required property string label }
    }
    Repeater { id: view; model: visual }
    Component.onCompleted: {
        console.log("all", visual.count, visual.items.count, selected.count, view.count)
        visual.items.addGroups(1, 2, "selected")
        visual.filterOnGroup = "selected"
        console.log("filter", visual.count, view.count, view.itemAt(0).label, selected.get(1).model.label)
        rows.move(2, 0, 1)
        console.log("move", visual.count, view.itemAt(0).label, selected.get(0).model.label)
        rows.setProperty(0, "label", "updated")
        console.log("role", view.itemAt(0).label)
        selected.remove(0)
        console.log("remove", view.count, view.itemAt(0).label, visual.items.count)
        visual.filterOnGroup = "items"
        console.log("reset", view.count, view.itemAt(2).label)
        Qt.quit()
    }
}
