import QtQuick

Item {
    id: root
    property int completions: 0
    Component {
        id: factory
        Item {
            required property string label
            Component.onCompleted: root.completions++
        }
    }
    Loader {
        id: loader
        sourceComponent: factory
    }
    Component.onCompleted: {
        console.log("missing", loader.status, loader.item === null, root.completions)
        Qt.quit()
    }
}
