import QtQuick

// The callbacks that the code of a base component hands over (a signal, Qt.callLater) keep the property of the base, whenever and by
// whomever they are called.
// Not compared: a function that the base only stores in a property or returns. Qt keeps the property of the base there too, the engine
// gives the one of the caller.
Item {
    id: main

    Base { id: item; property string name: "derived" }
    property int step: 0

    function state(title) {
        console.log(title, "| base saw", item.seen, "| derived", item.name, "| base", item.inline())
        item.seen = ""
    }

    Component.onCompleted: {
        item.connectSignal()
        item.connectChange()
        item.asked("one")
        main.state("signal")
        item.name = "derived changed"
        main.state("derived written")
        item.connectMethod()
        item.asked("two")
        main.state("method connected")
        item.disconnectMethod()
        item.connectAndDrop()
        item.asked("three")
        main.state("after disconnect")
        item.connectNested()
        item.asked("four")
        item.later()
    }

    // waits for the deferred calls themselves: how long they take is not part of the test
    Timer {
        interval: 20
        running: true
        repeat: true
        onTriggered: {
            if (item.seen.indexOf("[later") < 0)
                return
            main.state("later")
            Qt.quit()
        }
    }
}
