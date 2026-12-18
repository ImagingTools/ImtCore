import QtQuick 2.12

// A dialog loaded by a Loader holds a Loader whose `active` follows a property of the dialog that is set only after the dialog is made
// (the editors of the application wait so for their parameters). Qt reads the first value of `active` before it loads: the item is made
// only when the property turns it on, never before with the values the dialog does not have yet.
Item {
    id: root
    width: 300
    height: 200

    property bool showDialog: false

    Loader {
        id: outer
        active: root.showDialog
        sourceComponent: Component {
            Item {
                id: dialog
                property bool started: false
                property string objectId: ""

                Loader {
                    id: inner
                    active: dialog.started
                    sourceComponent: Component {
                        Item {
                            Component.onCompleted: console.log("inner made with", JSON.stringify(dialog.objectId))
                        }
                    }
                }

                Component.onCompleted: console.log("dialog made, inner item", inner.item !== null)
            }
        }
    }

    Timer {
        interval: 20
        running: true
        onTriggered: {
            root.showDialog = true
            outer.item.objectId = "T1"
            outer.item.started = true
            console.log("inner item", outer.item.children[0].item !== null)
            Qt.quit()
        }
    }
}
