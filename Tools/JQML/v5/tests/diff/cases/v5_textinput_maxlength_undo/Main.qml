import QtQuick

Item {
    TextInput {
        id: input
        text: "abc"
    }

    function report(label) {
        console.log(label, input.text, input.canUndo, input.canRedo)
    }

    Component.onCompleted: {
        input.insert(3, "d")
        input.undo()
        input.redo()
        report("before maximumLength")
        input.readOnly = true
        report("readOnly")
        input.insert(0, "Q")
        report("insert while readOnly")
        input.remove(0, 1)
        report("remove while readOnly")
        input.readOnly = false
        report("after readOnly")
        input.maximumLength = 5
        report("after maximumLength")
        Qt.quit()
    }
}
