import QtQuick
import "library.js" as Library
import "helper.js" as Helper

Item {
    id: root
    function note(value){ console.log("note", value) }
    Component.onCompleted: {
        Qt.callLater(root.note, "start")
        Library.make().then(root.note)
        Helper.make().then(root.note)
        Promise.resolve("qml").then(root.note)
        console.log("local", Helper.local("shadow"))
    }
    Timer { interval: 100; running: true; onTriggered: Qt.quit() }
}
