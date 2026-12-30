import QtQuick

Item {
    id: root
    width: 200
    height: 100
    Item {
        id: field
        width: 80
        height: 60
        containmentMask: mask
        Item { id: mask; x: 10; y: 5; width: 20; height: 10 }
    }
    Row {
        id: row
        Item { width: 13; height: 12 }
        Item { width: 20; height: 9 }
    }
    Component.onCompleted: {
        console.log("visible", root.visibleChildren.length, field.visibleChildren.length)
        field.visible = false
        console.log("hidden", root.visibleChildren.length, field.visibleChildren.length)
        field.visible = true
        console.log("mask", field.contains(Qt.point(1, 1)), field.contains(Qt.point(14, 8)), field.contains(Qt.point(30, 8)))
        console.log("default", field.focusPolicy, field.activeFocusOnTab)
        field.focusPolicy = Qt.StrongFocus
        console.log("strong", field.focusPolicy, field.activeFocusOnTab)
        field.activeFocusOnTab = false
        console.log("click", field.focusPolicy, field.activeFocusOnTab)
        field.activeFocusOnTab = true
        console.log("restore", field.focusPolicy, field.activeFocusOnTab)
        row.ensurePolished()
        console.log("polish", row.width, row.height)
        Qt.quit()
    }
}
