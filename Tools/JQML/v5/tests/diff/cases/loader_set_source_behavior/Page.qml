import QtQuick

Item {
    property int value: 0
    property bool animationRunning: animation.running
    Behavior on value {
        NumberAnimation { id: animation; duration: 10000 }
    }
    Component.onCompleted: console.log("created", value, animation.running)
}
