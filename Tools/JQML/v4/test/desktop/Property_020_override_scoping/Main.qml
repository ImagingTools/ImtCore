import QtQuick

// A property declared again by a derived component: the code of a component sees the property it knows of, the code of the derived
// component and the code outside see the derived one.
Item {
    id: main

    Base {
        id: sender
        property int requestId: 7
        onRequestIdChanged: console.log("derived handler", sender.requestId)
        function derived() {
            return [requestId, sender.requestId, this.requestId].join(",")
        }
    }

    Middle {
        id: chain
        property string requestId: "top"
        property real count: 0.5
        function topState() {
            return [requestId, count].join(",")
        }
    }

    Base {
        id: plain
    }

    Named {
        id: named
        property string name: "derived"
        function fromDerived(key) { return named[key] }
    }

    function namedState(title) {
        console.log(title, "| base", named.own(), "| derived", named.name, "| outside alias", named.viaAlias, named.childAlias)
    }

    Component {
        id: maker
        Base {
            property int requestId: 0
        }
    }

    function state(title) {
        console.log(title, "| outside", sender.requestId, "| derived", sender.derived(), "| base", sender.own(), "|", sender.shown, "|", sender.childText)
    }

    Component.onCompleted: {
        main.state("start")
        console.log("send returns", sender.send("uuid-1"))
        main.state("after send")
        console.log("unqualified returns", sender.unqualified("uuid-2"))
        main.state("after unqualified")
        sender.requestId = 42
        main.state("after write outside")
        sender.bump()
        main.state("after bump")

        console.log("chain", chain.requestId, chain.count, "| top", chain.topState(), "| middle", chain.middleState(), "| base", chain.own(), chain.bump(), "|", chain.shown)
        chain.send("uuid-3")
        console.log("chain after send", chain.requestId, "| base", chain.own(), "| middle", chain.middleState())

        console.log("plain", plain.send("uuid-4"), plain.own(), plain.requestId, plain.shown)

        let made = maker.createObject(main, { requestId: 5 })
        console.log("made", made.requestId, made.own())
        made.send("uuid-5")
        console.log("made after send", made.requestId, made.own())
        main.namedState("named start")
        named.writeAlias("by alias")
        main.namedState("after write through alias")
        named.viaAlias = "alias outside"
        main.namedState("after alias written outside")
        console.log("keys", named.readKey("name"), named.readBuilt(), named["name"], named.fromDerived("name"), named.readThroughOtherFile())
        named.writeBuilt("by key")
        main.namedState("after write by key")
        named["name"] = "key outside"
        main.namedState("after key written outside")
        named.described = named.fromDerived
        console.log("base calls a function of the derived file", named.askDerived())
        named.push = true
        main.namedState("after Binding")
        Qt.quit()
    }
}
