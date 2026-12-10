import QtQuick

// hasOwnProperty of an item answers true for its properties, as in Qt: the declared ones (in its own file and in the file of its
// type), the readonly ones and those of the base type (width, color). A Loader sets the properties of its item that way.
Item {
    id: root
    width: 100
    height: 100
    property int own: 1

    Component {
        id: comp
        Card { property int extra: 2 }
    }

    Loader {
        id: loader
        sourceComponent: comp
        onLoaded: {
            if (item.hasOwnProperty("messageText"))
                item.messageText = "set"
        }
    }

    Card { id: direct }

    function has(o, names) {
        var out = []
        for (var i = 0; i < names.length; i++)
            out.push(names[i] + ":" + o.hasOwnProperty(names[i]))
        return out.join(" ")
    }

    Component.onCompleted: {
        var names = ["messageText", "popupContainer", "accent", "extra", "width", "color", "objectName", "close", "closed", "missing"]
        console.log("loaded", has(loader.item, names), loader.item.messageText)
        console.log("direct", has(direct, names))
        console.log("root", has(root, ["own", "width", "missing"]))
        Qt.quit()
    }
}
