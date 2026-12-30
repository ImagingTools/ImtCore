import QtQuick

Item {
    id: root
    width: 300
    height: 200

    ListModel {
        id: listModel

        Component.onCompleted: {
            append({})
            append({})
            append({})
            console.log("model done", count, listView.count, listView.currentIndex,
                        listView.currentItem === null, listView.itemAtIndex(0) === null,
                        JSON.stringify(get(0)))
            console.log("ListModel.onCompleted")
        }
    }

    ListView {
        id: listView
        width: root.width
        height: root.height
        model: listModel

        delegate: Item {
            width: listView.width
            height: 50
            Component.onCompleted: console.log("delegate", index)
        }
    }

    Component.onCompleted: {
        console.log("root done", listModel.count, listView.count, listView.currentIndex,
                    listView.currentItem === null)
        Qt.quit()
    }
}
