import QtQuick

Item {
    id: root

    property string name: "base"
    property string seen: ""

    signal asked(string value)

    function inline() { return [1].map(function() { return root.name })[0] }
    function connectSignal() { root.asked.connect(function(value) { root.seen += "[asked " + root.name + " " + value + "]"; root.name = "by signal" }) }
    function connectChange() { root.nameChanged.connect(function() { root.seen += "[changed " + name + "]" }) }
    function connectNested() {
        root.asked.connect(function() {
            Qt.callLater(function() { root.seen += "[nested " + root.name + "]" })
        })
    }
    function handler(value) { root.seen += "[method " + root.name + "]" }
    function connectMethod() { root.asked.connect(root.handler) }
    function disconnectMethod() { root.asked.disconnect(root.handler) }
    function connectAndDrop() {
        let callback = function() { root.seen += "[dropped]" }
        root.asked.connect(callback)
        root.asked.disconnect(callback)
    }
    function later() { Qt.callLater(function() { root.seen += "[later " + root.name + "]"; root.name = "written later" }) }
    function bind(source) { root.name = Qt.binding(function() { return root.seen === "" ? source.value : source.value + " " + root.name.length }) }
}
