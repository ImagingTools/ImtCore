import QtQuick

// A function of another file: it reads and writes what its own file knows of the object it is given.
QtObject {
    function read(object, key) { return object[key] }
}
