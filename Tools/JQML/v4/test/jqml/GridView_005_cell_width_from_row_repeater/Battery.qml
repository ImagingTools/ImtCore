import QtQuick

// As BatteryIndicator of IotPlatform: a frame around the level and a cap on its right.
Item {
    id: battery
    property int count: 5
    property int spacing: 4
    property int barWidth: 4
    property int mainMargin: 0
    width: frame.width + cap.width
    height: 20

    Rectangle {
        id: frame
        width: level.width + 2 * battery.mainMargin
        height: parent.height
        color: "transparent"
        border.color: "gray"
        border.width: 2

        Level {
            id: level
            anchors.centerIn: parent
            height: parent.height - 2 * battery.mainMargin
            count: battery.count
            spacing: battery.spacing
            barWidth: battery.barWidth
        }
    }

    Rectangle {
        id: cap
        anchors.left: frame.right
        anchors.verticalCenter: frame.verticalCenter
        height: frame.height / 2
        width: 4
    }
}
