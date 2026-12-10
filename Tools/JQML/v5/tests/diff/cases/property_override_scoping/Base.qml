import QtQuick

Item {
    id: root

    property string requestId: "base-initial"
    property int count: 1
    property string shown: "base sees " + root.requestId + " / " + count
    property alias childText: inner.text

    signal asked()

    function send(value) {
        root.requestId = value
        return root.requestId
    }

    function unqualified(value) {
        requestId = value
        return requestId
    }

    function bump() {
        count++
        return count
    }

    function own() {
        return [requestId, root.requestId, this.requestId].join(",")
    }

    onRequestIdChanged: console.log("base handler", root.requestId)

    Text {
        id: inner
        text: "child of base " + root.requestId
    }
}
