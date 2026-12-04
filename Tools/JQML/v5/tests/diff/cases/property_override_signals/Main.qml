import QtQuick

// A property declared again by a derived component: the change signal that the base reaches as a member (root.nameChanged,
// root["nameChanged"]) and the one of its Connections are those of the derived property; its handler onNameChanged and its
// bindings follow the property of the base.
Item {
    id: main

    Base { id: item; property int name: 1 }

    function state(title) {
        console.log(title, "| log", item.log, "| derived", item.name, "| inner", item.innerSeen)
        item.log = ""
    }

    Component.onCompleted: {
        console.log("start", item.name, item.innerSeen, item.key("name"), item.key("nameChanged"))
        item.connectByKey()
        item.name = 2
        main.state("derived written")
        item.write("by base")
        main.state("base written")
        Qt.quit()
    }
}
