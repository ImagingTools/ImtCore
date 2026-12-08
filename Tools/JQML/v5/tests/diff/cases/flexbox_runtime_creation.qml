import QtQuick

Item {
    id: root
    width: 200
    height: 100

    Component.onCompleted: {
        const layout = Qt.createQmlObject('import QtQuick; import QtQuick.Layouts; FlexboxLayout { width: 100; direction: FlexboxLayout.RowReverse; Rectangle { implicitWidth: 20; implicitHeight: 10 } }', root)
        Qt.callLater(function() {
            console.log("runtime", layout.children[0].x, layout.children[0].width)
            Qt.quit()
        })
    }
}
