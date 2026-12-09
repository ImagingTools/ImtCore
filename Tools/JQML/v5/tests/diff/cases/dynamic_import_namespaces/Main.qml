import QtQuick
import ModA 1.0 as M
import ModB 1.0 as M

Item {
    id: root
    Component.onCompleted: {
        var source = "import QtQuick; import ModA 1.0 as M; import ModB 1.0 as M; "
                   + "Item { M.Thing { id: thing } M.OnlyA { id: onlyA } M.OnlyB { id: onlyB } "
                   + "property string result: thing.name + '|' + onlyA.name + '|' + onlyB.name + '|' + M.Style.name }"
        try {
            var object = Qt.createQmlObject(source, root)
            console.log("dynamic namespaces", object.result)
        } catch(error) {
            console.log("creation failed")
        }
        Qt.quit()
    }
}
