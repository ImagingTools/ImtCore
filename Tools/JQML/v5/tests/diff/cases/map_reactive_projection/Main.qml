import QtQuick
import QtLocation
import QtPositioning

Item {
    id: root
    width: 400
    height: 300
    property int centerChanges: 0
    property int pinCoordinateChanges: 0
    property int circleCenterChanges: 0
    property int rectangleCornerChanges: 0
    property int pathChanges: 0
    property real boundLatitude: map.center.latitude
    property real boundZoom: map.zoomLevel
    property real lastSignaledLatitude: 0

    Plugin { id: osm; name: "osm" }

    Map {
        id: map
        anchors.fill: parent
        plugin: osm
        center: QtPositioning.coordinate(50, 10)
        zoomLevel: 8
        bearing: 0
        onCenterChanged: {
            root.centerChanges++
            root.lastSignaledLatitude = map.center.latitude
        }
        MapQuickItem {
            id: pin
            coordinate: QtPositioning.coordinate(51, 11)
            onCoordinateChanged: root.pinCoordinateChanges++
            sourceItem: Rectangle { width: 8; height: 8; color: "red" }
        }
        MapCircle {
            id: circle
            center: QtPositioning.coordinate(49, 9)
            radius: 300
            color: "#804080c0"
            onCenterChanged: root.circleCenterChanges++
        }
        MapRectangle {
            id: area
            topLeft: QtPositioning.coordinate(50.2, 9.8)
            bottomRight: QtPositioning.coordinate(49.8, 10.2)
            color: "#8040c080"
            onTopLeftChanged: root.rectangleCornerChanges++
        }
        MapPolyline {
            id: route
            path: [QtPositioning.coordinate(50, 9.9), QtPositioning.coordinate(50.1, 10.1)]
            onPathChanged: root.pathChanges++
        }
    }

    Component.onCompleted: {
        console.log("copyrights", map.copyrightsVisible)
        map.copyrightsVisible = false
        console.log("copyrights hidden", map.copyrightsVisible)
        var start = map.fromCoordinate(QtPositioning.coordinate(50.1, 10), false)
        map.zoomLevel = 8.5
        console.log("fractional", map.zoomLevel, root.boundZoom)
        map.bearing = 45
        var turned = map.fromCoordinate(QtPositioning.coordinate(50.1, 10), false)
        console.log("bearing", Math.round(start.x * 1000) / 1000, Math.round(start.y * 1000) / 1000,
            Math.round(turned.x * 1000) / 1000, Math.round(turned.y * 1000) / 1000)
        map.center.latitude = 52
        console.log("center nested", map.center.latitude, root.boundLatitude, root.centerChanges, root.lastSignaledLatitude)
        pin.coordinate.latitude = 52
        circle.center.latitude = 48
        area.topLeft.longitude = 9.7
        console.log("nested coordinates", pin.coordinate.latitude, root.pinCoordinateChanges, circle.center.latitude, root.circleCenterChanges, area.topLeft.longitude, root.rectangleCornerChanges)
        map.center.latitude = 200
        console.log("invalid nested center", map.center.latitude, map.center.longitude, root.centerChanges)
        var sameCenter = root.centerChanges
        var samePin = root.pinCoordinateChanges
        map.center.latitude = 52
        pin.coordinate.latitude = 52
        console.log("unchanged coordinates", root.centerChanges - sameCenter, root.pinCoordinateChanges - samePin)
        map.center = map.center
        pin.coordinate = pin.coordinate
        console.log("unchanged assigned coordinates", root.centerChanges - sameCenter, root.pinCoordinateChanges - samePin)
        console.log("initial signals", root.centerChanges, root.pinCoordinateChanges)
        var oldPath = route.pathLength()
        route.addCoordinate(QtPositioning.coordinate(50.2, 10.2))
        console.log("path changed", oldPath, route.pathLength(), route.coordinateAt(2).latitude, root.pathChanges)
        var coordinateCopy = route.coordinateAt(0)
        coordinateCopy.latitude = 1
        console.log("path copy", route.coordinateAt(0).latitude)
        pin.coordinate = QtPositioning.coordinate(200, 0)
        console.log("invalid marker visibility", pin.visible)
        pin.coordinate = QtPositioning.coordinate(52, 11)
        console.log("restored marker visibility", pin.visible)
        Qt.quit()
    }
}
