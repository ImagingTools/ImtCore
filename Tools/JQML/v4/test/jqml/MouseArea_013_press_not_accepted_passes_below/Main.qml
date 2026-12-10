import QtQuick
import QtTest

// `mouse.accepted = false` in onPressed hands the press to the MouseArea below: that one is pressed, released and clicked; the
// one that refused gets neither released nor clicked nor canceled.
Item {
    id: root
    width: 200
    height: 200
    property string log: ""
    TestCase { id: tc; name: "mouse"; when: windowShown }

    MouseArea {
        id: below
        anchors.fill: parent
        onPressed: root.log += "bP "
        onReleased: root.log += "bR "
        onClicked: root.log += "bC "
        onCanceled: root.log += "bX "
    }

    MouseArea {
        id: above
        x: 50
        y: 50
        width: 100
        height: 100
        onPressed: {
            root.log += "aP "
            mouse.accepted = false
        }
        onReleased: root.log += "aR "
        onClicked: root.log += "aC "
        onCanceled: root.log += "aX "
    }

    MouseArea {
        id: accepting
        width: 40
        height: 40
        onPressed: root.log += "cP "
        onReleased: root.log += "cR "
        onClicked: root.log += "cC "
    }

    function out(name) {
        console.log(name, "[" + root.log.trim() + "]")
        root.log = ""
    }

    Timer {
        interval: 100
        running: true
        onTriggered: {
            tc.mouseClick(above, 10, 10)
            out("refused")
            tc.mouseClick(accepting, 5, 5)
            out("accepted")
            tc.mousePress(above, 20, 20)
            console.log("during the press", above.pressed, below.pressed, above.containsPress, below.containsPress)
            tc.mouseRelease(above, 20, 20)
            out("press and release")
            Qt.quit()
        }
    }
}
