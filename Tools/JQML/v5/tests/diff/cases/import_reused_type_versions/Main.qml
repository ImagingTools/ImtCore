import QtQuick
import Mod 1.0

Item {
    id: root
    Thing { id: thing }
    Component.onCompleted: {
        console.log("static", thing.label)
        try {
            var first = Qt.createQmlObject('import QtQuick; import Mod 1.0; Thing {}', root)
            var second = Qt.createQmlObject('import QtQuick; import Mod 2.0; Thing {}', root)
            console.log("dynamic", first.label, second.label)
        } catch(error) {
            console.log("creation failed")
        }
        Qt.quit()
    }
}
