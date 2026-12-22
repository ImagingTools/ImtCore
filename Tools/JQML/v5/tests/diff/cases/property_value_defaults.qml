import QtQuick
Item {
    Item { id: first; property point value; property size dimensions; property rect bounds }
    Item { id: second; property point value; property size dimensions; property rect bounds }
    Component.onCompleted: {
        first.value.x = 8
        first.dimensions.width = 12
        first.bounds.y = 5
        console.log("independent", second.value.x, second.dimensions.width, second.bounds.y)
        var point = Qt.point(2, 3)
        first.value = point
        point.x = 9
        console.log("copy", first.value.x, first.value.y)
        first.value = "3,4"
        first.dimensions = "6x7"
        first.bounds = "1,2,3x4"
        console.log("strings", first.value, first.dimensions, first.bounds)
        first.value = {x: "5", y: "6"}
        console.log("numeric fields", typeof first.value.x, first.value.x + first.value.y)
        Qt.quit()
    }
}
