import QtQuick

// A hidden child or one without a size takes no cell; showing it again moves the others, and so does a child that grows.
// Each change is read on the next step, after the positioner has laid out again.
Item {
    width: 400
    height: 300

    property int step: 0

    Grid {
        id: grid
        columns: 2
        spacing: 5
        Rectangle { id: a; width: 20; height: 20 }
        Rectangle { id: hidden; width: 40; height: 40; visible: false }
        Rectangle { id: zero; width: 0; height: 30 }
        Rectangle { id: b; width: 30; height: 10 }
        Rectangle { id: c; width: 10; height: 15 }
    }

    function out(name) {
        console.log(name, "grid", grid.width, grid.height, "a", a.x, a.y, "b", b.x, b.y, "c", c.x, c.y)
    }

    Timer {
        id: next
        interval: 50
        onTriggered: {
            if (step === 0) { out("start"); hidden.visible = true }
            else if (step === 1) { out("shown"); zero.width = 12 }
            else if (step === 2) { out("sized"); b.width = 60 }
            else { out("grown"); Qt.quit(); return }
            step++
            next.start()
        }
    }

    Component.onCompleted: next.start()
}
