import QtQuick
import QtQuick.Layouts

// A FlexboxLayout that wraps puts the items in lines; alignContent shares the free room across among the lines, rowGap and
// columnGap override gap, WrapReverse starts the lines from the far side.
Item {
    width: 400
    height: 500

    FlexboxLayout {
        id: lines
        width: 200
        height: 150
        wrap: FlexboxLayout.Wrap
        alignContent: FlexboxLayout.AlignSpaceBetween
        gap: 10
        rowGap: 4
        Rectangle { id: a; implicitWidth: 80; implicitHeight: 20 }
        Rectangle { id: b; implicitWidth: 80; implicitHeight: 30 }
        Rectangle { id: c; implicitWidth: 80; implicitHeight: 25 }
        Rectangle { id: d; implicitWidth: 120; implicitHeight: 10 }
    }

    FlexboxLayout {
        id: centered
        y: 170
        width: 200
        height: 150
        wrap: FlexboxLayout.Wrap
        alignContent: FlexboxLayout.AlignCenter
        justifyContent: FlexboxLayout.JustifyEnd
        Rectangle { id: e; implicitWidth: 120; implicitHeight: 20 }
        Rectangle { id: f; implicitWidth: 120; implicitHeight: 20 }
    }

    FlexboxLayout {
        id: reversed
        y: 340
        width: 200
        height: 100
        wrap: FlexboxLayout.WrapReverse
        Rectangle { id: g; implicitWidth: 150; implicitHeight: 20 }
        Rectangle { id: h; implicitWidth: 150; implicitHeight: 30 }
    }

    Timer {
        interval: 50
        running: true
        onTriggered: {
            console.log("lines", a.x, a.y, b.x, b.y, c.x, c.y, d.x, d.y)
            console.log("centered", e.x, e.y, f.x, f.y)
            console.log("reversed", g.x, g.y, h.x, h.y)
            Qt.quit()
        }
    }
}
