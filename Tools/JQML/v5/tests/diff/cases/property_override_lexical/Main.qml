import QtQuick

// A function keeps the properties of the file it is written in, wherever it is stored and whoever calls it; a built-in property that a
// derived component declares again stays the built-in one for the base.
Item {
    id: main

    // made, and its functions with it, before anything is declared again
    Reader { id: reader; Component.onCompleted: reader.read(main, "x") }
    Component { id: earlyMaker; Early { property string name: "derived" } }
    Component { id: baseMaker; Base { property string name: "derived" } }
    Component { id: sizedMaker; Sized { property string implicitWidth: "mine"; property string enabled: "mine" } }

    property var item: null

    function sizes(sized) {
        return "base " + sized.seen() + " | derived " + sized.implicitWidth + " " + sized.enabled
    }

    Component.onCompleted: {
        let item = baseMaker.createObject(main)
        main.item = item
        item.keep()
        console.log("stored", item.stored(), reader.call(item.stored), item.own(), item.name)
        item.keepArrow()
        console.log("stored arrow", item.stored(), reader.call(item.stored))
        console.log("returned", item.make()(), reader.call(item.make()))
        item.makeWriter()("by returned function")
        console.log("returned writer", item.own(), item.name)

        let early = earlyMaker.createObject(main)
        early.reader = reader
        console.log("function of another file", early.through(), early.own === undefined)

        let sized = sizedMaker.createObject(main)
        console.log("built-in", main.sizes(sized))
        sized.write()
        console.log("built-in write", main.sizes(sized))
        sized.implicitWidth = "other"
        console.log("built-in derived written", main.sizes(sized))

        Qt.quit()
    }
}
