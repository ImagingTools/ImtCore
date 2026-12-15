import QtQuick

Item {
    id: root
    width: 400
    height: 400

    ListModel { id: rows; dynamicRoles: true }

    Component {
        id: rowDelegate
        Item {
            id: row
            width: 100
            height: 30
            implicitWidth: 100
            implicitHeight: 30
            property var roles: model
            property bool hasLate: "late" in row.roles
            objectName: "item" in row.roles ? row.roles.item.m_name : ""
        }
    }

    Repeater { id: repeater; model: rows; delegate: rowDelegate }
    ListView { id: list; width: 100; height: 100; model: rows; delegate: rowDelegate }
    GridView { id: grid; x: 100; width: 100; height: 100; cellWidth: 100; cellHeight: 30; model: rows; delegate: rowDelegate }
    TableView { id: table; x: 200; width: 100; height: 100; model: rows; delegate: rowDelegate }

    function trace(label, row){
        if (!row){
            console.log(label, "no delegate")
            return
        }
        console.log(label, row.objectName, "item" in row.roles, "empty" in row.roles,
                    "absentValue" in row.roles, "missing" in row.roles,
                    "index" in row.roles, "modelData" in row.roles, row.hasLate)
    }

    Component.onCompleted: {
        rows.append({ item: { m_name: "ProLife" }, empty: null, absentValue: undefined })
        rows.append({ item: { m_name: "Puma" }, empty: null, absentValue: undefined })
        inspect.start()
    }

    Timer {
        id: inspect
        interval: 100
        onTriggered: {
            table.forceLayout()
            root.trace("repeater", repeater.itemAt(0))
            root.trace("list", list.itemAtIndex(0))
            root.trace("grid", grid.itemAtIndex(0))
            root.trace("table", table.itemAtCell(Qt.point(0, 0)))
            rows.setProperty(0, "late", null)
            rows.setProperty(0, "item", { m_name: "Updated" })
            root.trace("repeater changed", repeater.itemAt(0))
            root.trace("list changed", list.itemAtIndex(0))
            root.trace("grid changed", grid.itemAtIndex(0))
            root.trace("table changed", table.itemAtCell(Qt.point(0, 0)))
            Qt.quit()
        }
    }
}
