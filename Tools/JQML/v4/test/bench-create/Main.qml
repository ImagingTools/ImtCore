import QtQuick

Item {
    id: root
    width: 800
    height: 600
    property int columnCount: 24
    property var rowData: ({ a: "alpha", b: "beta" })

    Component {
        id: cellComp
        Item {
            id: cell
            property int columnIndex: -1
            property var rowDelegate: null
            property bool ready: rowDelegate !== null && columnIndex >= 0
            property string value: ready ? String(root.rowData.a) + columnIndex : ""
            width: 100
            height: 40
            Rectangle {
                anchors.fill: parent
                color: cell.columnIndex % 2 === 0 ? "#ffffff" : "#eeeeee"
                border.width: 1
                border.color: "#cccccc"
            }
            Text {
                anchors.fill: parent
                anchors.leftMargin: 8
                anchors.rightMargin: 8
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
                font.pixelSize: 14
                color: cell.ready ? "#000000" : "#888888"
                text: cell.value
            }
            onReadyChanged: if (ready) cell.width = 100 + columnIndex % 3
        }
    }

    Row { id: row }

    Component.onCompleted: {
        let n = 3000;
        let start = Date.now();
        for (let i = 0; i < n; i++) {
            let obj = cellComp.createObject(row);
            obj.columnIndex = i % 24;
            obj.rowDelegate = root;
        }
        let t = Date.now() - start;
        console.log("created " + n + " in " + t + " ms, " + (t * 1000 / n).toFixed(1) + " us each");
        Qt.quit();
    }
}
