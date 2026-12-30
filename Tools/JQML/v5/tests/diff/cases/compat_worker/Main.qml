import QtQuick
import QtQml.WorkerScript

Item {
    ListModel {
        id: rows
        ListElement { label: "one" }
        ListElement { label: "two" }
    }
    WorkerScript {
        id: worker
        source: "work.mjs"
        onMessage: function(reply) {
            console.log("synced", rows.count, rows.get(0).label, rows.get(1).label, rows.get(2).label, reply)
            Qt.quit()
        }
    }
    Component.onCompleted: {
        console.log("original", rows.count, rows.get(0).label)
        worker.sendMessage({ rows: rows })
    }
}
