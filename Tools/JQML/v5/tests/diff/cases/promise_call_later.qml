import QtQuick

Item {
    id: root
    function note(value){ console.log("note", value) }
    function chain(){
        console.log("chain")
        Qt.callLater(root.note, "nested")
    }
    Component.onCompleted: {
        Qt.callLater(root.note, "first")
        Qt.callLater(root.chain)
        Promise.resolve(1).then(function(){
            console.log("promise")
            Qt.callLater(root.note, "last")
        })
    }
    Timer { interval: 100; running: true; onTriggered: Qt.quit() }
}
