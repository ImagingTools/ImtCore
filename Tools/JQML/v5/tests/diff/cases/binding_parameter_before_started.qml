import QtQuick 2.12

// The dialogs of the application: a dialog makes its decorator with createObject, the decorator loads the content the dialog gives, the
// content binds to a property of the dialog. The dialog manager loads the dialog, sets its parameters and then emits started: the
// handler of started reads the content, whose binding has the parameter already, as in Qt.
Item {
    id: root
    width: 300
    height: 200

    Component {
        id: decoratorComp
        Item {
            id: decorator
            property Item baseElement: null
            Loader {
                id: bodyLoader
                sourceComponent: decorator.baseElement ? decorator.baseElement.contentComp : undefined
                onLoaded: decorator.baseElement.contentItem = bodyLoader.item
            }
        }
    }

    Component {
        id: dialogComp
        Item {
            id: dialog
            property string itemId: ""
            property Item contentItem: null
            property var decorator_: null
            property Component contentComp: Component {
                Item {
                    property alias view: view
                    Item {
                        id: view
                        property string contractId: dialog.itemId
                        readonly property bool isNew: view.contractId === ""
                    }
                }
            }
            signal started()
            onStarted: console.log("started: content", dialog.contentItem !== null, "contractId", JSON.stringify(dialog.contentItem ? dialog.contentItem.view.contractId : "-"), "isNew", dialog.contentItem ? dialog.contentItem.view.isNew : "-")
            Component.onCompleted: {
                dialog.decorator_ = decoratorComp.createObject(dialog)
                dialog.decorator_.baseElement = dialog
            }
        }
    }

    ListModel { id: dialogs }

    Repeater {
        model: dialogs
        delegate: Loader {
            id: dialogLoader
            sourceComponent: model.Component
            onLoaded: {
                for (let key in model.Parameters)
                    dialogLoader.item[key] = model.Parameters[key]
                dialogLoader.item.started()
            }
        }
    }

    Timer {
        interval: 20
        running: true
        onTriggered: {
            dialogs.append({"Component": dialogComp, "Parameters": {"itemId": "C1"}})
            Qt.quit()
        }
    }
}
