import QtQuick

Item {
    Flickable {
        id: view
        width: 100
        height: 100
        contentWidth: 300
        contentHeight: 300
        contentX: 50
        contentY: 60
    }
    Component.onCompleted: {
        view.resizeContent(400, 500, Qt.point(100, 120))
        console.log(view.contentX, view.contentY, view.contentWidth, view.contentHeight)
        view.resizeContent(500, 600, Qt.point(0, 0))
        console.log(view.contentX, view.contentY, view.contentWidth, view.contentHeight)
        Qt.quit()
    }
}
