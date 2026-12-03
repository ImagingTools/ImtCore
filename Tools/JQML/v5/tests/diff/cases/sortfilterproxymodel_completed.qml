// SortFilterProxyModel with Component.onCompleted: the handler runs (the proxy kept a flag named $complete, which hid
// QtObject.$complete() that emits it: "obj.$complete is not a function" and the application was not built)
import QtQuick
import QtQml.Models
Item {
    ListModel { id: src; ListElement { n: 2 } ListElement { n: 1 } }
    SortFilterProxyModel {
        id: proxy
        model: src
        sorters: [ RoleSorter { roleName: "n" } ]
        Component.onCompleted: console.log("proxy completed", proxy.rowCount())
    }
    Component.onCompleted: { console.log("root completed", proxy.rowCount()); Qt.quit() }
}
