import QtQuick
import QtQuick.Layouts

// One item named by a LayoutItemProxy in each of two layouts: the proxy of the visible layout places it; switching the
// layouts moves it to the other one.
Item {
    id: root
    width: 400
    height: 300
    property bool wide: true

    Rectangle { id: target; color: "red"; implicitWidth: 40; implicitHeight: 20 }

    RowLayout {
        id: rowLayout
        visible: root.wide
        width: 300
        Rectangle { id: lead; Layout.preferredWidth: 100; Layout.preferredHeight: 20 }
        LayoutItemProxy { id: rowProxy; target: target; Layout.fillWidth: true }
    }

    ColumnLayout {
        id: columnLayout
        visible: !root.wide
        y: 100
        height: 150
        Rectangle { id: top; Layout.preferredWidth: 20; Layout.preferredHeight: 60 }
        LayoutItemProxy { id: columnProxy; target: target; Layout.fillHeight: true }
    }

    function out(name) {
        console.log(name, "target", target.visible, target.x, target.y, target.width, target.height, target.parent === rowProxy ? "row proxy" : target.parent === columnProxy ? "column proxy" : "elsewhere")
    }

    property int step: 0

    Timer {
        id: next
        interval: 50
        onTriggered: {
            if (step === 0) { out("wide"); root.wide = false }
            else if (step === 1) { out("narrow"); root.wide = true }
            else { out("wide again"); Qt.quit(); return }
            step++
            next.start()
        }
    }

    Component.onCompleted: next.start()
}
