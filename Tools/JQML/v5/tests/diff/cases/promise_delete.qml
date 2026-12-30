import QtQuick

Item {
    id: root
    Component {
        id: factory
        QtObject {
            function report(){ console.log("method") }
            Component.onDestruction: console.log("destroy")
        }
    }
    Component.onCompleted: {
        let item = factory.createObject(root)
        let ready = Promise.resolve()
        ready.then(function(){ console.log("before") })
        item.destroy()
        Qt.callLater(item.report)
        ready.then(function(){ console.log("after") })
        Qt.callLater(function(){ console.log("closure") })
    }
    Timer { interval: 100; running: true; onTriggered: Qt.quit() }
}
