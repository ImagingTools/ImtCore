import QtQuick
import "sub" as Sub

Item {
    Sub.Child { id: child }
    Loader { id: loader; source: "missing/Child.qml" }
    Component.onCompleted: {
        console.log("missing", loader.status === Loader.Error, loader.item === null)
        loader.source = "sub/Child.qml"
        console.log("ok", loader.status === Loader.Ready, loader.item.objectName)
        console.log("path", Qt.resolvedUrl("icon.svg", child.nested).toString().endsWith("/sub/icon.svg"))
        Qt.quit()
    }
}
