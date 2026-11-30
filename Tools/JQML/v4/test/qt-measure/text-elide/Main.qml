// Text.elide in desktop Qt, alone and together with wrapMode, height and maximumLineCount: what each case reports and, in a
// monospace font, how many columns the cut text keeps. The expected values of test/text-elide.mjs come from here.
// QT_QPA_PLATFORM=offscreen QT_FORCE_STDERR_LOGGING=1 qml.exe Main.qml
import QtQuick

Item {
    id: root
    width: 800
    height: 600

    property var texts: [
        ["words", "one two three four five six seven eight"],
        ["solid", "abcdefghijklmnopqrstuvwxyz0123456789"],
        ["breaks", "first line is long enough\nsecond"]
    ]
    property var elides: [["Left", Text.ElideLeft], ["Right", Text.ElideRight], ["Middle", Text.ElideMiddle], ["None", Text.ElideNone]]
    property var modes: [["NoWrap", Text.NoWrap], ["WordWrap", Text.WordWrap], ["WrapAnywhere", Text.WrapAnywhere], ["Wrap", Text.Wrap]]
    // 0: not set
    property var limits: [{ h: 0, max: 0 }, { h: 25, max: 0 }, { h: 0, max: 2 }]

    TextMetrics {
        id: metrics
        font.family: "Courier New"
        font.pixelSize: 10
        text: "abcdefghij"
    }

    Component {
        id: textComp
        Text {
            font: metrics.font
        }
    }

    Component.onCompleted: {
        let column = metrics.advanceWidth / 10
        console.log("column", column)
        for (let t = 0; t < texts.length; t++) {
            for (let e = 0; e < elides.length; e++) {
                for (let m = 0; m < modes.length; m++) {
                    for (let l = 0; l < limits.length; l++) {
                        let props = { text: texts[t][1], elide: elides[e][1], wrapMode: modes[m][1], width: 10 * column + 0.5 }
                        if (limits[l].h > 0)
                            props.height = limits[l].h
                        if (limits[l].max > 0)
                            props.maximumLineCount = limits[l].max
                        let label = textComp.createObject(root, props)
                        console.log(texts[t][0], elides[e][0], modes[m][0], "h", limits[l].h, "max", limits[l].max,
                                    "| lines", label.lineCount, "truncated", label.truncated,
                                    "content", (label.contentWidth / column).toFixed(2), label.contentHeight,
                                    "implicit", (label.implicitWidth / column).toFixed(2), label.implicitHeight)
                        label.destroy()
                    }
                }
            }
        }
        Qt.quit()
    }
}
