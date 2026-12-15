import QtQuick
import QtLocation
import QtPositioning
Item {
    width:400; height:300
    Plugin { id:osm; name:"osm" }
    Map {
        id:map; anchors.fill:parent
        MapQuickItem {
            id:pin
            coordinate { latitude:51.5073; longitude:-0.1277 }
            sourceItem:Rectangle {width:8;height:8}
        }
        MapCircle { id:circle; center {latitude:51.5073;longitude:-0.1277} radius:1000 }
        MapRectangle { id:area
            topLeft {latitude:51.6;longitude:-0.2}
            bottomRight {latitude:51.4;longitude:0}
        }
    }
    Component.onCompleted: {
        console.log("defaults",map.center.latitude,map.center.longitude,map.center.isValid,map.zoomLevel,map.minimumZoomLevel,map.maximumZoomLevel,map.bearing,map.mapReady)
        console.log("coordinate groups",pin.coordinate.isValid,circle.center.isValid,area.topLeft.isValid,area.bottomRight.isValid)
        map.center.latitude=52
        console.log("default center field",map.center.latitude,map.center.longitude,map.center.isValid)
        map.plugin=osm
    }
    Timer {interval:100;running:true;onTriggered:{
        console.log("plugin",map.mapReady,map.zoomLevel,map.minimumZoomLevel)
        Qt.quit()
    }}
}
