import QtQuick
import QtQuick.Layouts

// A RowLayout in a ColumnLayout (and the other way round) asks its parent layout for the size of its children: the sum
// along its direction with the spacing, the largest across.
Item {
    width: 400
    height: 300

    ColumnLayout {
        id: outer
        spacing: 6
        RowLayout {
            id: row
            spacing: 4
            Rectangle { id: r0; Layout.preferredWidth: 30; Layout.preferredHeight: 20 }
            Rectangle { id: r1; Layout.preferredWidth: 50; Layout.preferredHeight: 35 }
        }
        Rectangle { id: below; Layout.preferredWidth: 40; Layout.preferredHeight: 10 }
        ColumnLayout {
            id: inner
            spacing: 2
            Rectangle { id: c0; Layout.preferredWidth: 15; Layout.preferredHeight: 12 }
            Rectangle { id: c1; Layout.preferredWidth: 25; Layout.preferredHeight: 8 }
        }
    }

    RowLayout {
        id: line
        y: 150
        width: 300
        spacing: 10
        ColumnLayout {
            id: stack
            Rectangle { id: s0; Layout.preferredWidth: 60; Layout.preferredHeight: 20 }
            Rectangle { id: s1; Layout.preferredWidth: 20; Layout.preferredHeight: 30 }
        }
        Rectangle { id: fill; Layout.fillWidth: true; Layout.preferredHeight: 15 }
    }

    Timer {
        interval: 50
        running: true
        onTriggered: {
            console.log("outer", outer.width, outer.height, outer.implicitWidth, outer.implicitHeight)
            console.log("row", row.x, row.y, row.width, row.height, row.implicitWidth, row.implicitHeight)
            console.log("r", r0.x, r0.y, r0.width, r0.height, r1.x, r1.y, r1.width, r1.height)
            console.log("below", below.x, below.y, below.width, below.height)
            console.log("inner", inner.x, inner.y, inner.width, inner.height, "c", c0.y, c1.y)
            console.log("line", line.width, line.height, "stack", stack.x, stack.width, stack.height, "fill", fill.x, fill.width)
            console.log("s", s0.x, s0.y, s0.width, s1.x, s1.y, s1.width)
            Qt.quit()
        }
    }
}
