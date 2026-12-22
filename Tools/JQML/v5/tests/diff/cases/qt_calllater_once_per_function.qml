import QtQuick 2.12

// Qt.callLater called again with the same function before the engine returns to the event loop calls it once, with the arguments of the
// last call; a method of an item is the same function at every reading. The page of the contracts asks so for one reload when several
// of its properties change together.
Item {
    id: root
    width: 100
    height: 100

    property int refreshes: 0
    property string lastArgument: ""

    function refresh(argument) {
        root.refreshes++
        root.lastArgument = argument === undefined ? "" : argument
        console.log("refresh with", root.lastArgument)
    }

    function other() {
        console.log("other ran")
    }

    // The same method of two objects is two functions: each runs
    component Counter: Item {
        property string name: ""
        function report() {
            console.log("report of", name)
        }
    }
    Counter { id: first; name: "first" }
    Counter { id: second; name: "second" }

    Timer {
        interval: 10
        running: true
        onTriggered: {
            Qt.callLater(root.refresh, "first")
            Qt.callLater(root.refresh, "second")
            Qt.callLater(root.other)
            Qt.callLater(root.refresh, "third")
            Qt.callLater(first.report)
            Qt.callLater(second.report)
            console.log("before the event loop", root.refreshes)
            check.start()
        }
    }

    Timer {
        id: check
        interval: 300
        onTriggered: {
            console.log("refreshes", root.refreshes, root.lastArgument)
            Qt.quit()
        }
    }
}
