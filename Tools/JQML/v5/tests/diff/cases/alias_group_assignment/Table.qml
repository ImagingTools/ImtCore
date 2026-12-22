import QtQuick

Rectangle {
    id: tableRoot
    property int base: 1000
    property int plain: 1
    property alias cache: list.cacheBuffer
    property alias headerColor: header.color
    property alias innerWidth: middle.rectWidth
    property alias pixelSize: label.font.pixelSize
    property alias title: label.text
    Rectangle { id: header; color: "red" }
    ListView { id: list; cacheBuffer: tableRoot.base }
    Text { id: label; text: "own"; font.pixelSize: 11 }
    Item {
        id: middle
        property alias rectWidth: rect.width
        Rectangle { id: rect; width: 5 }
    }
}
