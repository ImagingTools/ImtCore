import QtQuick
import QtQml.Models
import Qt.labs.qmlmodels

Item {
    id: root
    TreeModel {
        id: source
        TableModelColumn { display: "name" }
        rows: [{name:"A", rows:[{name:"A1"}, {name:"A2"}]}, {name:"B"}]
    }
    DelegateModel {
        id: visual
        model: source
        delegate: Item { required property string display }
    }
    Repeater { id: view; model: visual }
    function report() { console.log("rows", view.count, view.itemAt(0).display) }
    Component.onCompleted: {
        root.report()
        visual.rootIndex = visual.modelIndex(0)
        root.report()
        source.appendRow(visual.rootIndex, {name:"A3"})
        root.report()
        visual.rootIndex = visual.parentModelIndex()
        root.report()
        Qt.quit()
    }
}
