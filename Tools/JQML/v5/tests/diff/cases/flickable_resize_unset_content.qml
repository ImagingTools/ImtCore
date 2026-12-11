import QtQuick

Item {
    Flickable {
        id: view
        width: 100
        height: 100
        contentX: 20
        contentY: 30
    }
    Component.onCompleted: {
        view.resizeContent(200, 300, Qt.point(10, 20))
        console.log(view.contentX, view.contentY, view.contentWidth, view.contentHeight)
        Qt.quit()
    }
}
