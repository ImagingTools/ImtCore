import QtQuick

// topLeftRadius, topRightRadius, bottomRightRadius, bottomLeftRadius (Qt 6.7): a corner that is not set follows `radius`,
// one that is set keeps its value when `radius` changes.
Item {
    width: 400
    height: 300

    Rectangle { id: plain; width: 100; height: 50; radius: 10 }
    Rectangle {
        id: corners
        y: 60
        width: 100
        height: 50
        radius: 8
        topLeftRadius: 20
        bottomRightRadius: 0
    }
    Rectangle { id: big; y: 120; width: 40; height: 30; topRightRadius: 100 }

    function radii(r) {
        return [r.radius, r.topLeftRadius, r.topRightRadius, r.bottomRightRadius, r.bottomLeftRadius].join(" ")
    }

    Component.onCompleted: {
        console.log("plain", radii(plain))
        console.log("corners", radii(corners))
        console.log("big", radii(big))
        corners.radius = 5
        console.log("radius changed", radii(corners))
        corners.topRightRadius = 3
        corners.radius = 12
        console.log("one more corner", radii(corners))
        plain.radius = 0
        console.log("no radius", radii(plain))
        Qt.quit()
    }
}
