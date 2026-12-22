import QtQuick
import QtQuick.Window

// The item tree of a Window ends at it: walking up the parents from an item in the window stops after the window's own item,
// and does not reach the item that declares the window.
Item {
    id: root
    width: 200
    height: 200

    Window {
        id: win
        width: 100
        height: 100
        Item {
            id: inner
            width: 10
            height: 10
            Item { id: deeper; width: 5; height: 5 }
        }
    }

    function ancestors(item) {
        var count = 0
        var reachedRoot = false
        for (var p = item.parent; p; p = p.parent) {
            count++
            if (p === root)
                reachedRoot = true
        }
        return count + " " + reachedRoot
    }

    Component.onCompleted: {
        console.log("window has no parent", !win.parent)
        console.log("inner", ancestors(inner))
        console.log("deeper", ancestors(deeper))
        Qt.quit()
    }
}
