import QtQuick

GridView {
    id: view
    width: 200
    height: 120
    cellWidth: 50
    cellHeight: 40
    model: 51
    header: Item { height: 15; width: 200 }
    footer: Item { height: 25; width: 200 }
    delegate: Item { width: 50; height: 40 }
    Component.onCompleted: {
        view.forceLayout()
        console.log("edges", view.headerItem.y, view.footerItem.y, view.contentY, view.contentHeight)
        view.positionViewAtIndex(24, GridView.Beginning)
        console.log("begin", view.contentY)
        view.positionViewAtIndex(24, GridView.Center)
        console.log("center", view.contentY)
        view.positionViewAtIndex(24, GridView.End)
        console.log("end", view.contentY)
        view.positionViewAtIndex(24, GridView.Contain)
        console.log("contain", view.contentY)
        view.positionViewAtIndex(24, GridView.Visible)
        console.log("visible", view.contentY)
        view.positionViewAtEnd()
        console.log("bottom", view.contentY, view.atYEnd)
        view.positionViewAtBeginning()
        console.log("top", view.contentY, view.atYBeginning)
        view.layoutDirection = Qt.RightToLeft
        view.forceLayout()
        console.log("rtl", view.effectiveLayoutDirection, view.itemAtIndex(0).x, view.indexAt(185, 15))
        Qt.quit()
    }
}
