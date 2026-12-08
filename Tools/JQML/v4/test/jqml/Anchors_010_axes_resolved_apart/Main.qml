import QtQuick

// The two axes of anchors are resolved apart, as in Qt: an item whose y follows a sibling while the x of that sibling follows it
// is not a loop. Declared in either order, both items get their places, and keep them when the parent is resized.
Item {
    id: root
    width: 100
    height: 50

    Item {
        id: first
        width: root.width
        height: 50
        Rectangle {
            id: battery
            anchors.verticalCenter: icon.verticalCenter
            anchors.right: parent.right
            anchors.rightMargin: 4
            width: 26
            height: 12
        }
        Rectangle {
            id: icon
            anchors.right: battery.left
            anchors.rightMargin: 6
            anchors.top: parent.top
            anchors.topMargin: 4
            width: 14
            height: 14
        }
    }

    Item {
        id: second
        width: root.width
        height: 50
        Rectangle {
            id: label
            anchors.left: parent.left
            anchors.leftMargin: 10
            anchors.bottom: parent.bottom
            anchors.bottomMargin: badge.height
            width: 30
            height: 10
        }
        Rectangle {
            id: badge
            anchors.left: label.right
            anchors.verticalCenter: label.verticalCenter
            width: 8
            height: 6
        }
    }

    function places() {
        return "icon " + icon.x + "," + icon.y + " battery " + battery.x + "," + battery.y
            + " label " + label.x + "," + label.y + " badge " + badge.x + "," + badge.y
    }

    Component.onCompleted: {
        console.log("completed", places())
        root.width = 200
        later.start()
    }

    Timer {
        id: later
        interval: 50
        onTriggered: {
            console.log("resized", places())
            Qt.quit()
        }
    }
}
