import QtQuick
import QtQuick.Layouts

// The items that fill a RowLayout share the room; one that Layout.maximumWidth or Layout.minimumWidth stops leaves the rest
// to the others.
Item {
    width: 400
    height: 300

    RowLayout {
        id: row
        width: 300
        spacing: 0
        Rectangle { id: a; Layout.fillWidth: true; Layout.maximumWidth: 50; Layout.preferredHeight: 10 }
        Rectangle { id: b; Layout.fillWidth: true; Layout.preferredHeight: 10 }
        Rectangle { id: c; Layout.fillWidth: true; Layout.preferredHeight: 10 }
    }

    ColumnLayout {
        id: col
        y: 50
        height: 120
        spacing: 5
        Rectangle { id: d; Layout.fillHeight: true; Layout.minimumHeight: 80; Layout.preferredHeight: 20; Layout.preferredWidth: 10 }
        Rectangle { id: e; Layout.fillHeight: true; Layout.preferredHeight: 20; Layout.preferredWidth: 10 }
        Rectangle { id: f; Layout.preferredHeight: 10; Layout.preferredWidth: 10 }
    }

    Timer {
        interval: 50
        running: true
        onTriggered: {
            console.log("row", a.x, a.width, b.x, b.width, c.x, c.width)
            console.log("col", d.y, d.height, e.y, e.height, f.y, f.height)
            row.width = 120
            col.height = 200
            later.start()
        }
    }

    Timer {
        id: later
        interval: 50
        onTriggered: {
            console.log("row", a.x, a.width, b.x, b.width, c.x, c.width)
            console.log("col", d.y, d.height, e.y, e.height, f.y, f.height)
            Qt.quit()
        }
    }
}
