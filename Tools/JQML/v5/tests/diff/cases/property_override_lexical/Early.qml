import QtQuick

Item {
    id: root
    property string name: "base"
    property var reader: null
    function through() { return root.reader.read(root, "name") }
}
