import QtQuick

Item {
    id: root

    property string name: "base"
    property var stored: null

    function keep() { root.stored = function() { return root.name } }
    function keepArrow() { root.stored = () => name }
    function make() { return function() { return root.name } }
    function makeWriter() { return function(value) { root.name = value } }
    function own() { return root.name }
}
