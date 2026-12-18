import QtQuick

Item {
    id: root
    function note(value){ console.log("note", value) }
    Timer {
        id: first
        interval: 0
        onTriggered: {
            console.log("first timer")
            Promise.resolve("from timer").then(root.note)
        }
    }
    Timer { id: last; interval: 0; onTriggered: console.log("last timer") }
    Timer { id: cancelled; interval: 0; onTriggered: console.log("unexpected") }
    Component.onCompleted: {
        first.start()
        last.start()
        Promise.resolve("first").then(function(value){
            console.log(value)
            cancelled.stop()
            return "second"
        }).then(root.note)
        Qt.callLater(function(){
            console.log("call")
            Qt.callLater(root.note, "nested")
        })
        last.restart()
        cancelled.start()
    }
    Timer { interval: 100; running: true; onTriggered: Qt.quit() }
}
