import QtQuick

Item {
    id: root
    Component {
        id: page
        Item {
            property int value: 0
            property var settings: ({ value: 1 })
            Component.onCompleted: console.log("created", value, settings.value)
        }
    }
    Component.onCompleted: {
        let item = page.createObject(root, { "value": 3, "settings.value": 5, "missing": 4 })
        console.log("properties", item.value, item.settings.value, item.missing === undefined)
        item.destroy()
        Qt.quit()
    }
}
