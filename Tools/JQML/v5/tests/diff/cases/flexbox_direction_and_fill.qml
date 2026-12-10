import QtQuick
import QtQuick.Layouts

// FlexboxLayout along a column and along a row: Layout.fillWidth shares the free room, Layout.minimumWidth and
// Layout.maximumWidth bound it, Layout.preferredWidth replaces the implicit size, oversized items retain their preferred widths,
// FlexboxLayout.alignSelf overrides alignItems, a reversed direction starts from the far end.
Item {
    width: 400
    height: 400

    FlexboxLayout {
        id: column
        width: 100
        height: 200
        direction: FlexboxLayout.Column
        justifyContent: FlexboxLayout.JustifyCenter
        alignItems: FlexboxLayout.AlignStart
        gap: 5
        Rectangle { id: c0; implicitWidth: 40; implicitHeight: 30 }
        Rectangle { id: c1; implicitWidth: 60; implicitHeight: 20; FlexboxLayout.alignSelf: FlexboxLayout.AlignEnd }
        Rectangle { id: c2; implicitWidth: 20; implicitHeight: 40; FlexboxLayout.alignSelf: FlexboxLayout.AlignCenter }
    }

    FlexboxLayout {
        id: fill
        y: 220
        width: 300
        height: 40
        Rectangle { id: g0; implicitWidth: 50; implicitHeight: 20; Layout.fillWidth: true }
        Rectangle { id: g1; implicitWidth: 50; implicitHeight: 20; Layout.fillWidth: true; Layout.maximumWidth: 70 }
        Rectangle { id: g2; implicitWidth: 40; implicitHeight: 20; Layout.preferredWidth: 80 }
    }

    FlexboxLayout {
        id: shrink
        y: 280
        width: 150
        height: 40
        alignItems: FlexboxLayout.AlignStretch
        Rectangle { id: s0; implicitWidth: 100; implicitHeight: 20 }
        Rectangle { id: s1; implicitWidth: 100; implicitHeight: 20; Layout.minimumWidth: 90 }
        Rectangle { id: s2; implicitWidth: 50 }
    }

    FlexboxLayout {
        id: reverse
        y: 340
        width: 200
        height: 30
        direction: FlexboxLayout.RowReverse
        justifyContent: FlexboxLayout.JustifySpaceBetween
        Rectangle { id: v0; implicitWidth: 30; implicitHeight: 10 }
        Rectangle { id: v1; implicitWidth: 40; implicitHeight: 10 }
        Rectangle { id: v2; implicitWidth: 50; implicitHeight: 10 }
    }

    Timer {
        interval: 50
        running: true
        onTriggered: {
            console.log("column", c0.x, c0.y, c1.x, c1.y, c2.x, c2.y)
            console.log("fill", g0.x, g0.width, g1.x, g1.width, g2.x, g2.width)
            console.log("shrink", s0.x, s0.width, s0.height, s1.x, s1.width, s2.x, s2.width, s2.height)
            console.log("reverse", v0.x, v1.x, v2.x)
            console.log("enums", FlexboxLayout.Row, FlexboxLayout.Column, FlexboxLayout.Wrap, FlexboxLayout.AlignStretch, FlexboxLayout.JustifySpaceEvenly)
            Qt.quit()
        }
    }
}
