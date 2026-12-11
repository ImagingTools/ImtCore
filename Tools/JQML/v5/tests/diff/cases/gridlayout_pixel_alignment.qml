import QtQuick
import QtQuick.Layouts

// A GridLayout of items with no Layout.* properties: the place and the size of each item, as it reads them.
Item {
    width: 400
    height: 300

    GridLayout {
        id: grid
        width: 200
        height: 100
        columns: 2
        columnSpacing: 10
        rowSpacing: 4
        Rectangle { id: a; implicitWidth: 30; implicitHeight: 20 }
        Rectangle { id: b; implicitWidth: 50; implicitHeight: 10 }
        Rectangle { id: c; implicitWidth: 20; implicitHeight: 30 }
    }

    Timer {
        interval: 50
        running: true
        onTriggered: {
            console.log("a", a.x, a.y, a.width, a.height)
            console.log("b", b.x, b.y, b.width, b.height)
            console.log("c", c.x, c.y, c.width, c.height)
            Qt.quit()
        }
    }
}
