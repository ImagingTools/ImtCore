import QtQuick

Base {
    id: middle

    property int count: 100

    function middleState() {
        return [middle.count, count, middle.requestId].join(",")
    }
}
