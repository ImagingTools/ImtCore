import QtQuick

QtObject {
    function read(object, key) { return object[key] }
    function call(fn) { return fn() }
}
