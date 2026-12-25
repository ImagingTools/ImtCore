import QtQuick

Item {
    id: root
    property string trace: ""
    property bool checkedLater: false
    function checkStatus() {
        // Qt can report a missing local file immediately or after Loading.
        if (loader.status === Loader.Loading)
            return root.trace === "L"
        return loader.status === Loader.Error && (root.trace === "E" || root.trace === "LE")
    }
    function finish() {
        if (loader.status === Loader.Error && root.checkedLater) {
            console.log("missing", root.checkStatus(), loader.item === null, loader.progress)
            Qt.quit()
        }
    }
    Loader {
        id: loader
        asynchronous: true
        source: "MissingPage.qml"
        onStatusChanged: {
            if (loader.status === Loader.Loading) root.trace += "L"
            else if (loader.status === Loader.Error) root.trace += "E"
            else root.trace += "unexpected"
            root.finish()
        }
    }
    Component.onCompleted: {
        console.log("root", root.checkStatus(), loader.item === null)
        Qt.callLater(function() {
            console.log("later", root.checkStatus(), loader.item === null)
            root.checkedLater = true
            root.finish()
        })
    }
}
