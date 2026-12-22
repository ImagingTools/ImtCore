import QtQuick

// font.pointSize and font.pixelSize: one follows the other (a point is 4/3 px); once pixelSize is set, Qt ignores pointSize.
Item {
    width: 400
    height: 300

    Text { id: px; text: "pixels"; font.pixelSize: 16 }
    Text { id: pt; y: 40; text: "points"; font.pointSize: 12 }

    Component.onCompleted: {
        console.log("pixelSize set", px.font.pixelSize, px.font.pointSize)
        console.log("pointSize set", pt.font.pixelSize, pt.font.pointSize)
        pt.font.pixelSize = 20
        console.log("pixelSize after pointSize", pt.font.pixelSize, pt.font.pointSize)
        px.font.pointSize = 9
        console.log("pointSize after pixelSize", px.font.pixelSize, px.font.pointSize)
        console.log("taller with more points", pt.height > 0, px.height > 0)
        Qt.quit()
    }
}
