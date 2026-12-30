import QtQuick

Rectangle {
    property string messageText: ""
    property var popupContainer: null
    readonly property string accent: messageText === "" ? "none" : "some"
    signal closed()
    function close() { closed() }
}
