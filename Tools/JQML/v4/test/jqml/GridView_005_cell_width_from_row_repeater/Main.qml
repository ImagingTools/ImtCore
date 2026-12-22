import QtQuick

// A cell of a GridView (as the day cell of the calendar of DeviceDetailCard) has a battery on its right, as wide as the Row of
// a Repeater in it, and an icon anchored to the left of the battery: the icon stays beside the battery, it does not overlap it.
Item {
    width: 400
    height: 200

    GridView {
        id: grid
        width: 400
        height: 200
        cellWidth: 100
        cellHeight: 50
        model: 8
        delegate: Item {
            width: grid.cellWidth
            height: grid.cellHeight
            property alias battery: battery
            property alias icon: icon

            Battery {
                id: battery
                anchors.verticalCenter: icon.verticalCenter
                anchors.right: parent.right
                anchors.rightMargin: 4
                height: 12
                mainMargin: 4
                count: 4
                spacing: 2
                barWidth: 2
            }

            Rectangle {
                id: icon
                anchors.right: battery.left
                anchors.rightMargin: 6
                anchors.top: parent.top
                anchors.topMargin: 4
                width: 14
                height: width
            }
        }
    }

    function cell(i) {
        var it = grid.itemAtIndex(i)
        return i + ": battery " + it.battery.x + " " + it.battery.width + " icon " + it.icon.x
    }

    Component.onCompleted: {
        console.log("completed", cell(0), cell(5))
        later.start()
    }

    Timer {
        id: later
        interval: 50
        onTriggered: {
            console.log("later", cell(0), cell(5))
            Qt.quit()
        }
    }
}
