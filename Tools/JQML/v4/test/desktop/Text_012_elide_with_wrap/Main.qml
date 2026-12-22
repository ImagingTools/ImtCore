import QtQuick

// Elide together with wrapping: only a text of one line is cut. Wrapped lines are not, an explicit break is not, a word that WordWrap
// cannot break is. ElideMiddle keeps as many characters of the start as of the end. A change of the mode cuts the text again.
Item {
    id: root
    width: 400
    height: 200

    property var texts: [
        "one two three four five six seven eight",
        "abcdefghijklmnopqrstuvwxyz0123456789",
        "one abcdefghijklmnopqrstuvwxyz two",
        "abcdefghijklmnopqrstu\nsecond"
    ]
    property var elides: [Text.ElideLeft, Text.ElideRight, Text.ElideMiddle, Text.ElideNone]
    property var modes: [Text.NoWrap, Text.WordWrap, Text.WrapAnywhere, Text.Wrap]
    property var widths: [5, 10, 20, 30, 50, 100.5, 110, 360, 370]

    Text {
        id: label
        font.pixelSize: 10
        width: 100
    }

    function show(name) {
        console.log(name, label.contentWidth, label.contentHeight, label.lineCount, label.truncated, label.implicitWidth, label.implicitHeight)
    }

    Component.onCompleted: {
        for (let t = 0; t < root.texts.length; t++) {
            label.text = root.texts[t]
            for (let m = 0; m < root.modes.length; m++) {
                label.wrapMode = root.modes[m]
                for (let e = 0; e < root.elides.length; e++) {
                    label.elide = root.elides[e]
                    root.show(t + " " + m + " " + e)
                }
            }
        }

        label.wrapMode = Text.NoWrap
        label.text = root.texts[1]
        for (let w = 0; w < root.widths.length; w++) {
            label.width = root.widths[w]
            for (let e = 0; e < root.elides.length; e++) {
                label.elide = root.elides[e]
                root.show("width " + root.widths[w] + " " + e)
            }
        }
        Qt.quit()
    }
}
