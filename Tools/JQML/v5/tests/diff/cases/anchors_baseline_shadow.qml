import QtQuick

Item {
    id: root
    Item {
        id: target
        x: 11
        y: 7
        width: 100
        height: 40
        property real baselineOffset: 13
    }
    Item {
        id: child
        width: 10
        height: 8
        anchors.baseline: target.baseline
        anchors.baselineOffset: 2
    }
    Component.onCompleted: {
        console.log('initial', child.y, target.baselineOffset)
        target.baselineOffset = 15
        console.log('changed', child.y, target.baselineOffset)
        Qt.quit()
    }
}
