import QtQuick

Item {
    id: root

    FocusScope {
        id: firstScope
        focus: true
        onFocusChanged: console.log("firstScope", focus)

        Item {
            id: first
            focus: true
            onFocusChanged: console.log("first", focus)
        }
    }

    FocusScope {
        id: secondScope
        focus: true
        onFocusChanged: console.log("secondScope", focus)

        Item {
            id: second
            focus: true
            onFocusChanged: console.log("second", focus)
        }
    }

    Component.onCompleted: {
        console.log("start", firstScope.focus, first.focus, secondScope.focus, second.focus)
        first.forceActiveFocus()
        console.log("first active", firstScope.focus, first.focus, secondScope.focus, second.focus)
        second.forceActiveFocus()
        console.log("second active", firstScope.focus, first.focus, secondScope.focus, second.focus)
        Qt.quit()
    }
}
