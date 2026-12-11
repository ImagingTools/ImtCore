import QtQuick
import QtLocation
import QtPositioning
Item {
    id: root
    width: 400; height: 300
    property var created
    Component.onCompleted: {
        created = Qt.createQmlObject('import QtQuick; import QtLocation; import QtPositioning; Map { width:400; height:300; plugin:Plugin{name:"osm"} center:QtPositioning.coordinate(50,10); zoomLevel:6 }', root)
    }
    Timer {
        interval: 150; running: true
        onTriggered: {
            var p = root.created.fromCoordinate(QtPositioning.coordinate(50,10))
            console.log("created", root.created.width, root.created.height, root.created.center.latitude, root.created.center.longitude, root.created.zoomLevel)
            console.log("center", p.x.toFixed(3), p.y.toFixed(3))
            root.created.destroy()
            Qt.quit()
        }
    }
}
