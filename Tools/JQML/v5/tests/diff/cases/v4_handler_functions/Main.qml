import QtQuick

Item {
    id: root
    property var log: []
    property int value: 0
    signal said(string word)
    function add(entry) { log = log.concat([entry]) }

    Component.onCompleted: function() {
        root.add("completed")
        console.log("completed function", log)
        log = []
        value = 5
        console.log("changed function", log)
        log = []
        said("hi")
        console.log("Connections functions", log.slice().sort())
        log = []
        loader.active = false
        console.log("destruction function", log)
        Qt.quit()
    }
    onValueChanged: function() { root.add("value " + root.value) }

    Connections {
        target: root
        function onSaid(word) { root.add("function " + word) }
        onSaid: function(word) { root.add("handler " + word) }
    }

    Loader {
        id: loader
        sourceComponent: Item {
            Component.onDestruction: function() { root.add("destroyed") }
        }
    }

}
