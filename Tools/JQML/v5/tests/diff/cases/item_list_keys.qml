import QtQuick
Item {
    Item { id: target; Item {} Item {} }
    Component.onCompleted: {
        console.log("keys", Object.keys(target.children).join(","))
        Qt.quit()
    }
}
