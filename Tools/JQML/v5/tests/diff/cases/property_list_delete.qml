import QtQuick

Item {
    property list<QtObject> objects: [QtObject { objectName: "first" }, QtObject { objectName: "second" }]
    property int changes: 0
    onObjectsChanged: changes++
    Component.onCompleted: {
        let removed = delete objects[0]
        console.log(removed, objects.length, objects[0].objectName, changes)
        Qt.quit()
    }
}
