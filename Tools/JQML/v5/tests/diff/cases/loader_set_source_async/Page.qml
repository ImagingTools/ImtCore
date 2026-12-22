import QtQuick

Item {
    property string label: "default"
    property QtObject details: QtObject { property int value: 0 }
    Component.onCompleted: console.log("page", label, details.value)
}
