import QtQuick
import QtQuick as Quick
import QtQuick.Controls

Item {
    id: root
    width: 200
    height: 100

    CalendarModel { id: calendar; from: new Date(2026, 0, 1); to: new Date(2026, 1, 1) }
    Component {
        id: monthDelegate
        Item {
            width: 100
            height: 30
            implicitWidth: 100
            implicitHeight: 30
            property var roles: model
        }
    }
    Repeater {
        id: months
        model: calendar
        delegate: monthDelegate
    }
    TableView { id: table; width: 100; height: 100; model: calendar; delegate: monthDelegate }

    Component.onCompleted: inspect.start()

    Timer {
        id: inspect
        interval: 100
        onTriggered: {
            console.log("namespace", "Item" in Quick, "Rectangle" in Quick, "MissingType" in Quick)
            console.log("months", months.count)
            for (let i = 0; i < months.count; ++i){
                let roles = months.itemAt(i).roles
                console.log("month", roles.month, roles.year, "month" in roles, "year" in roles, "missing" in roles)
            }
            table.forceLayout()
            let cell = table.itemAtCell(Qt.point(0, 0))
            console.log("calendar table", cell.roles.month, cell.roles.year, "month" in cell.roles, "year" in cell.roles)
            Qt.quit()
        }
    }
}
