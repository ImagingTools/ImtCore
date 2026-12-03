import QtQuick

// onHeightChanged / onWidthChanged of a Text (and of an Item with a size) made after the window is shown: that the handler is called
// with a size (the sizes of a text depend on the fonts and are not compared).
Item {
    id: root
    width: 300
    height: 200

    property var notes: []
    function note() { notes.push(Array.prototype.join.call(arguments, " ")) }

    Component {
        id: cell
        Item {
            id: box
            width: 100
            height: 40
            property string tag: ""
            Text {
                id: label
                text: "hello world"
                onHeightChanged: root.note(box.tag, "text height", label.height > 0)
                onWidthChanged: root.note(box.tag, "text width", label.width > 0)
            }
            Text {
                id: wrapped
                y: 20
                width: 50
                wrapMode: Text.WordWrap
                text: "hello world again"
                onHeightChanged: root.note(box.tag, "wrapped height", wrapped.height > label.height)
            }
            Rectangle {
                id: rect
                x: 5
                width: 30
                height: 10
                onWidthChanged: root.note(box.tag, "rect width", rect.width)
                onXChanged: root.note(box.tag, "rect x", rect.x)
            }
        }
    }

    Timer {
        id: later
        interval: 50
        onTriggered: {
            cell.createObject(root, { tag: "second" })
            report.start()
        }
    }

    Timer {
        id: report
        interval: 50
        onTriggered: {
            root.notes.sort()
            for (var i = 0; i < root.notes.length; i++) console.log(root.notes[i])
            Qt.quit()
        }
    }

    Component.onCompleted: {
        cell.createObject(root, { tag: "first" })
        later.start()
    }
}
