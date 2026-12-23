import QtQuick
import QtQml.Models

Item {
    id: root
    width: 200
    height: 80
    DelegateModel {
        id: visual
        model: 50
        delegate: Item { width: 120; height: 20; property int edits: 0 }
    }
    ListView {
        id: view
        width: 120
        height: 80
        cacheBuffer: 0
        model: visual
    }
    Component.onCompleted: {
        visual.items.addGroups(1, "persistedItems")
        view.forceLayout()
        const saved = view.itemAtIndex(1)
        saved.edits = 7
        view.positionViewAtEnd()
        console.log("away", view.itemAtIndex(1) === null, visual.persistedItems.count)
        view.positionViewAtBeginning()
        console.log("back", view.itemAtIndex(1) === saved, view.itemAtIndex(1).edits)
        visual.items.removeGroups(1, "persistedItems")
        view.positionViewAtEnd()
        view.positionViewAtBeginning()
        console.log("released", view.itemAtIndex(1) !== saved, view.itemAtIndex(1).edits)
        Qt.quit()
    }
}
