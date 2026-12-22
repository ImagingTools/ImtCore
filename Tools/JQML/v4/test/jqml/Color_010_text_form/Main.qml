import QtQuick

// A color reads as text the way Qt names it: "#rrggbb" in lower case when it is opaque, "#aarrggbb" when it is not.
Item {
    id: root
    width: 100
    height: 100

    property color plain: "red"
    property color halfAlpha: "#80FF8000"
    property color clear: "transparent"
    property color upper: "#ABCDEF"
    property color shortForm: "#f80"

    Rectangle { id: rect; color: "#102030"; border.color: "#40FFFFFF" }
    Text { id: label; color: "steelblue" }

    Component.onCompleted: {
        console.log("props", plain, halfAlpha, clear, upper, shortForm)
        console.log("text", "" + plain, String(halfAlpha), rect.color + "")
        console.log("items", rect.color, rect.border.color, label.color, label.linkColor)
        console.log("made", Qt.rgba(1, 0, 0, 1), Qt.rgba(0, 0.5, 1, 0.5), Qt.hsla(0, 1, 0.5, 1), Qt.hsla(0.5, 1, 0.5, 0))
        rect.color = Qt.rgba(0, 1, 0, 0.25)
        plain = rect.color
        console.log("copied", rect.color, plain)
        Qt.quit()
    }
}
