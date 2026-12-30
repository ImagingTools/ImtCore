import QtQuick
import QtQml.Models
Item {
    id: root
    DelegateModel {
        id: visual
        model: ["one", "two"]
        delegate: Package {
            id: bundle
            property int sharedValue: 0
            Item { Package.name: "a"; objectName: "A" + modelData; property alias sharedValue: bundle.sharedValue }
            Item { Package.name: "b"; objectName: "B" + modelData; property alias sharedValue: bundle.sharedValue }
        }
    }
    Repeater { id: left; model: visual.parts.a }
    Repeater { id: right; model: visual.parts.b }
    Component.onCompleted: {
        left.itemAt(0).sharedValue = 12
        console.log("before", left.itemAt(0).objectName, right.itemAt(1).objectName)
        left.model = null
        console.log("after", right.itemAt(0).sharedValue, right.itemAt(1).sharedValue)
        Qt.quit()
    }
}
