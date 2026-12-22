import QtQuick

Item {
    id: root
    implicitWidth: 50
    enabled: true
    property real doubled: implicitWidth * 2
    function seen() { return [root.implicitWidth, root.enabled, doubled].join(" ") }
    function write() { root.implicitWidth = 70; enabled = false }
}
