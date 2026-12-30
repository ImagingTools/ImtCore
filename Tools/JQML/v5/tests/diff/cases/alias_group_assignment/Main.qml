import QtQuick

// `table.cache: 500` where table is an alias of an object and cache is itself an alias of its type: a constant, a binding
// evaluated in the document that writes it, an alias of an alias, and an alias of a component of a value type
Item {
    id: root
    property color menu: "#102030"
    property int base: 10

    View {
        id: view
        property int base: 20
        table.plain: 2
        table.cache: 500
        table.headerColor: root.menu
        table.innerWidth: base * 2
        table.pixelSize: root.base + 5
        table.title: "t" + root.base
    }

    View { id: untouched }

    function show(label, v) {
        let t = v.table
        console.log(label, t.plain, t.cache, t.headerColor, t.innerWidth, t.pixelSize, t.title)
    }

    Component.onCompleted: {
        show("initial", view)
        show("untouched", untouched)
        root.menu = "#405060"
        root.base = 30
        view.base = 40
        view.table.base = 7
        show("changed", view)
        view.table.headerColor = "blue"
        root.menu = "#708090"
        show("binding removed", view)
        Qt.quit()
    }
}
