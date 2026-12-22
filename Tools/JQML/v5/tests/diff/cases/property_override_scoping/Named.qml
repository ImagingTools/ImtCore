import QtQuick

Item {
    id: root

    property string name: "base"
    property alias viaAlias: root.name
    property alias childAlias: holder.viaChild
    property bool push: false
    property Reader reader: Reader {}

    function own() { return [root.name, root.viaAlias, root.childAlias].join(",") }
    function writeAlias(value) { root.viaAlias = value }
    function readKey(key) { return root[key] }
    function readBuilt() { let key = "na" + "me"; return root[key] }
    function writeBuilt(value) { let key = "na" + "me"; root[key] = value }
    function readThroughOtherFile() { return reader.read(root, "name") }
    function askDerived() { return root.described("na" + "me") }
    property var described: function(key) { return "" }

    Item {
        id: holder
        property alias viaChild: root.name
    }

    Binding { target: root; property: "name"; value: "from Binding"; when: root.push }
}
