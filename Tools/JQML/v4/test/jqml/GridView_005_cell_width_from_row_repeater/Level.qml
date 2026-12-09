import QtQuick

// As ValueLevelIndicator of imtcontrols: as wide as a row of bars made by a Repeater.
Rectangle {
    id: indicator
    width: row.width
    color: "transparent"
    property int count: 5
    property int barWidth: 4
    property int spacing: 4

    Row {
        id: row
        height: parent.height
        spacing: indicator.spacing
        Repeater {
            model: indicator.count
            delegate: Rectangle {
                anchors.bottom: parent.bottom
                width: indicator.barWidth
                height: indicator.height
                color: "green"
            }
        }
    }
}
