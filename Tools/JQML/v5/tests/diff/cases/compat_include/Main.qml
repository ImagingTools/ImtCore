import QtQuick
import "entry.js" as Script

Item {
    Component.onCompleted: {
        console.log("inclusion", Script.result(), Script.loaded)
        Qt.quit()
    }
}
