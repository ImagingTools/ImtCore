import QtQuick
import Mod 1.10
Item {
    id: root
    Thing { id: thing }
    Component.onCompleted: {
        console.log("static", thing.revision)
        var object = Qt.createQmlObject('import QtQuick; import Mod 1.10; Thing {}', root)
        console.log("dynamic", object.revision)
        Qt.quit()
    }
}
