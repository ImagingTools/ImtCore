import QtQuick

// maximumLineCount and the height of an elided Text: how many lines stay, whether the text is cut and how wide the rest is (a character is
// as wide as the pixel size here, so the width counts the characters of the longest line).
// Not compared: a last line that ends with an explicit break before a line too wide to follow it. Qt counts one cell more there, the
// line separator that the box font draws.
Item {
    id: root
    width: 400
    height: 300

    property var texts: [
        "one two three four five six seven eight",
        "ab cdefghijklm",
        "ab cd efghijklmn",
        "ab  cdefghijkl",
        "abcdefghij klm",
        "ab\ncd\nef",
        "abcd efgh\nij",
        "a\nbcdefgh\nef",
        "abcdefghijklmnop qr st",
        "one abcdefghijklmnopqrstuvwxyz three",
        "abcdefghijklmnopqrstuvwxyz0123456789",
        "ab cd"
    ]
    property var elides: [Text.ElideLeft, Text.ElideRight, Text.ElideMiddle, Text.ElideNone]
    property var modes: [Text.NoWrap, Text.WordWrap, Text.WrapAnywhere, Text.Wrap]
    // maximumLineCount and height, 0: not set
    property var limits: [[1, 0], [2, 0], [3, 0], [0, 5], [0, 10], [0, 20], [0, 29], [0, 80], [3, 25], [1, 25], [2, 25]]

    Component {
        id: textComp
        Text {
            font.pixelSize: 10
            width: 100
        }
    }

    function show(name, label) {
        console.log(name, label.lineCount, label.truncated, label.contentWidth, label.contentHeight, label.implicitHeight)
    }

    Component.onCompleted: {
        for (let t = 0; t < root.texts.length; t++) {
            for (let m = 0; m < root.modes.length; m++) {
                for (let e = 0; e < root.elides.length; e++) {
                    for (let l = 0; l < root.limits.length; l++) {
                        let props = { text: root.texts[t], wrapMode: root.modes[m], elide: root.elides[e] }
                        if (root.limits[l][0] > 0)
                            props.maximumLineCount = root.limits[l][0]
                        if (root.limits[l][1] > 0)
                            props.height = root.limits[l][1]
                        let label = textComp.createObject(root, props)
                        root.show(t + " " + m + " " + e + " " + l, label)
                        label.destroy()
                    }
                }
            }
        }

        // A change of a limit lays the text out again
        let label = textComp.createObject(root, { text: root.texts[0], wrapMode: Text.WordWrap, elide: Text.ElideRight })
        root.show("whole", label)
        label.maximumLineCount = 2
        root.show("two lines", label)
        label.maximumLineCount = 10
        root.show("ten lines", label)
        label.height = 30
        root.show("height", label)
        label.elide = Text.ElideNone
        root.show("no elide", label)
        label.elide = Text.ElideRight
        label.height = 50
        root.show("high enough", label)

        let padded = textComp.createObject(root, { text: root.texts[0], wrapMode: Text.WordWrap, elide: Text.ElideRight, height: 35, topPadding: 5, bottomPadding: 5 })
        root.show("padding", padded)
        let spaced = textComp.createObject(root, { text: root.texts[0], wrapMode: Text.WordWrap, elide: Text.ElideRight, height: 35, lineHeight: 1.5 })
        root.show("line height", spaced)
        Qt.quit()
    }
}
