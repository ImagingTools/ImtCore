import QtQuick

Item {
    id: root
    function note(value){ console.log("note", value) }
    Component.onCompleted: {
        let value = Promise.resolve(2)
        value.then(function(x){ throw x + 1 }).catch(function(reason){
            console.log("catch", reason)
            return Promise.resolve(4)
        }).then(root.note)
        Promise.resolve({then: function(resolve){ console.log("thenable"); resolve(5) }}).then(root.note)
        Qt.callLater(root.note, "tick")
        Promise.all([value, 1]).then(function(values){ console.log("all", values.join(",")) })
        Promise.race([Promise.reject("failed"), value]).catch(root.note)
        Promise.reject("pass").then().catch(root.note)
    }
    Timer { interval: 100; running: true; onTriggered: Qt.quit() }
}
