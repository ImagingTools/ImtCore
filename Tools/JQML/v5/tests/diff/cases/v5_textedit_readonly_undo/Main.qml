import QtQuick

Item {
    TextEdit {
        id: edit
        text: "abc"
    }

    function report(label) {
        console.log(label, edit.text, edit.canUndo, edit.canRedo)
    }

    Component.onCompleted: {
        edit.insert(3, "d")
        report("before readOnly")
        edit.readOnly = true
        report("readOnly")
        edit.readOnly = false
        report("after readOnly")
        Qt.quit()
    }
}
