import QtQuick

Item {
    id: root
    property string name: "base"
    property string log: ""
    function key(k) { return typeof root[k] }
    function connectByKey() { root["nameChanged"].connect(function() { root.log += "[key " + root.name + "]" }) }
    onNameChanged: root.log += "[handler " + root.name + "]"
    Connections {
        target: root
        function onNameChanged() { root.log += "[connections " + root.name + "]" }
    }
    Item {
        id: inner
        property string seen: root.name
    }
    property alias innerSeen: inner.seen
    function write(value) { root.name = value }
}
