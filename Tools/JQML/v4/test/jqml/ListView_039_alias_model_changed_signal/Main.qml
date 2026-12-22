import QtQuick

// The change signal of an alias of the model of a view, called by a script (a table told that the rows of its model are new):
// the handlers run and the view keeps its delegates, as the model is the same. So for a declared property, with a handler and with a
// function connected to the signal, and for a binding that reads the property.
Item {
    id: root
    width: 100
    height: 100

    property alias elements: list.model
    property int handled: 0

    onElementsChanged: handled++

    property int level: 3
    property int levelHandled: 0
    property int connectedRuns: 0
    // a value that changes without telling: the binding sees it when it runs again
    property var box: ({ n: 1 })
    property int boxed: level + box.n
    onLevelChanged: levelHandled++

    function onLevelConnected() {
        connectedRuns++
    }

    ListModel {
        id: rows
        ListElement { name: "a" }
        ListElement { name: "b" }
    }

    ListView {
        id: list
        anchors.fill: parent
        model: rows
        delegate: Text { height: 20; text: name }
    }

    Component.onCompleted: {
        var first = list.itemAtIndex(0)
        var before = handled
        root.elementsChanged()
        console.log("handled", handled - before, "same delegate", list.itemAtIndex(0) === first, "model", list.model === rows)
        root.levelChanged.connect(root.onLevelConnected)
        box.n = 5
        root.levelChanged()
        console.log("level", levelHandled, connectedRuns, boxed)
        rows.clear()
        rows.append({ "name": "c" })
        root.elementsChanged()
        later.start()
    }

    Timer {
        id: later
        interval: 50
        onTriggered: {
            console.log("refilled", list.count, list.itemAtIndex(0).text, handled)
            Qt.quit()
        }
    }
}
