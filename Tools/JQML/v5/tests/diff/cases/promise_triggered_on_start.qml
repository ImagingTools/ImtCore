import QtQuick

Item {
    id: root
    Timer {
        id: initial
        running: true
        interval: 10000
        triggeredOnStart: true
        onTriggered: console.log("initial", initial.running)
    }
    Timer {
        id: zero
        interval: 0
        triggeredOnStart: true
        onTriggered: console.log("zero", zero.running)
    }
    Timer {
        id: longTimer
        interval: 10000
        triggeredOnStart: true
        onTriggered: console.log("long", longTimer.running)
    }
    Component.onCompleted: {
        Promise.resolve().then(function(){ console.log("before") })
        zero.start()
        longTimer.start()
        Qt.callLater(function(){ console.log("call") })
        Promise.resolve().then(function(){
            console.log("after")
            longTimer.stop()
        })
    }
    Timer { interval: 100; running: true; onTriggered: Qt.quit() }
}
