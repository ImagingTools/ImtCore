import QtQuick

Rectangle {
    id: root
    width: 400
    height: 300
    property int clicks: 0

    Column {
        Button { id: first; label: "first"; onClicked: root.clicks++ }
        Badge { id: badge; value: root.clicks }
        Row {
            id: row
            Repeater { model: 3; Button { label: "rep " + index } }
        }
        ListView {
            id: list
            width: 300
            height: 40
            orientation: ListView.Horizontal
            model: 2
            delegate: Button { label: "row " + index }
        }
    }

    component Button: Rectangle {
        property alias label: caption.text
        signal clicked()
        width: 80
        height: 30
        Text { id: caption }
    }

    component Badge: Item {
        property int value: 0
        property alias inner: inner
        width: 200
        height: 30
        Button { id: inner; label: "clicks " + value }
    }

    Component.onCompleted: {
        console.log("inline before declaration", first.width, first.label)
        console.log("nested inline", badge.inner.label)
        console.log("Repeater inline", row.children[1].label, row.children[2].label, row.children[3].label)
        console.log("ListView inline", list.itemAtIndex(1).label)
        first.clicked()
        console.log("inline signal and binding", clicks, badge.inner.label)
        Qt.quit()
    }
}
