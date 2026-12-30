import QtQuick

// The parameters of a QML function may have types, and the function a return type (`function f(a: int): string`).
Item {
    id: root
    width: 400
    height: 300

    function add(a: int, b: int): int { return a + b }
    function label(name: string, count: real): string { return name + "=" + count }
    function untyped(a, b) { return a * b }
    function mixed(a, b: string) { return a + b }
    function none(): void { console.log("none called") }
    function items(list: var, item: Item): int { return list.length + (item === root ? 100 : 0) }

    Component.onCompleted: {
        console.log("add", add(2, 3))
        console.log("label", label("x", 1.5))
        console.log("untyped", untyped(4, 5))
        console.log("mixed", mixed(1, "b"))
        none()
        console.log("items", items([1, 2, 3], root))
        Qt.quit()
    }
}
