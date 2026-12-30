import QtQuick

Item {
    id: root
    function note(value){ console.log("note", value) }
    Component.onCompleted: {
        let finish
        let pending = new Promise(function(resolve){
            console.log("executor")
            finish = resolve
        })
        pending.then(function(value){
            console.log("early", value)
            Qt.callLater(root.note, "updated")
            return value + 1
        }).then(root.note)
        finish(10)
        finish(20)
        Qt.callLater(root.note, "original")
        pending.then(function(value){ console.log("late", value) })
        console.log("sync", Promise.resolve(pending) === pending)
    }
    Timer { interval: 100; running: true; onTriggered: Qt.quit() }
}
