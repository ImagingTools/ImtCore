import QtQuick

// Qt.lighter(color, factor = 1.5), Qt.darker(color, factor = 2.0) and Qt.tint(base, tint), as QColor computes them.
Item {
    width: 400
    height: 300

    Rectangle { id: lit; color: Qt.lighter("#336699") }
    Rectangle { id: dark; color: Qt.darker("#336699", 3) }
    Rectangle { id: tinted; color: Qt.tint("#ff0000", "#800000ff") }

    Component.onCompleted: {
        console.log("lighter", Qt.lighter("#336699"), Qt.lighter("#336699", 2), Qt.lighter("#ee8800", 1.5), Qt.lighter("#ffffff"), Qt.lighter("#000000"))
        console.log("lighter alpha", Qt.lighter("#80336699"), Qt.lighter("red", 1.0), Qt.lighter("red", 0.5))
        console.log("darker", Qt.darker("#336699"), Qt.darker("#336699", 1.5), Qt.darker("red", 3), Qt.darker("#ffffff", 4))
        console.log("tint", Qt.tint("#ff0000", "#800000ff"), Qt.tint("#336699", "#00ff0000"), Qt.tint("#336699", "#ffffffff"), Qt.tint("#80ff0000", "#4000ff00"))
        console.log("properties", Qt.colorEqual(lit.color, Qt.lighter("#336699")), Qt.colorEqual(dark.color, Qt.darker("#336699", 3)), Qt.colorEqual(tinted.color, Qt.tint("#ff0000", "#800000ff")))
        Qt.quit()
    }
}
