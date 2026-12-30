import QtQuick

Item {
    id: root
    Item {
        id: holder
        property alias list: holder.data
        property alias forwardedList: holder.list
    }

    Component.onCompleted: {
        var entry = Qt.createQmlObject('import QtQuick; Item { objectName: "added" }', root)
        holder.forwardedList.push(entry)
        console.log('list', holder.data.length, holder.forwardedList.length, holder.data[0] === entry, entry.parent === holder)
        Qt.quit()
    }
}
