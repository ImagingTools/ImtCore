import QtQuick

Item {
    id: root
    property point p: Qt.point(2, 3)
    property real scaled: p.x * 2
    property int changes: 0
    onPChanged: changes++
    Component.onCompleted: {
        p.x = 5
        console.log("pointField", p.x, p.y, scaled, changes)
        Qt.quit()
    }
}
