import QtQuick

// A Binding destroyed on its own gives the target its old value back; a Binding destroyed with the object it
// belongs to leaves the last value in the target (a page closed with its bindings to a singleton)
Item {
    id: root
    property bool plain: false
    property int source: 5
    property int bound: root.source
    property int stage: 0

    Component {
        id: ownComponent
        Binding { target: root; property: "plain"; value: true }
    }

    Component {
        id: holderComponent
        Item {
            id: holder
            property bool flag: true
            property int number: 20
            Binding { target: root; property: "plain"; value: holder.flag }
            Binding { target: root; property: "bound"; value: holder.number }
        }
    }

    Component.onCompleted: {
        let own = ownComponent.createObject(root)
        console.log("own binding", root.plain)
        own.destroy()
    }

    Timer {
        running: true
        repeat: true
        interval: 80
        onTriggered: {
            if (root.stage === 0) {
                console.log("own binding destroyed", root.plain)
                root.stage = 1
                let holder = holderComponent.createObject(root)
                console.log("holder bindings", root.plain, root.bound)
                holder.destroy()
            } else {
                console.log("holder destroyed", root.plain, root.bound)
                root.source = 7
                console.log("source changed", root.bound)
                Qt.quit()
            }
        }
    }
}
