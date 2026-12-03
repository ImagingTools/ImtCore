// Run: node --test tests/unit
// A property that a derived component declares again overrides the property of its base, and the code of the base keeps
// its own (QQmlPropertyCache: a name is resolved in the context of the file the code is written in). The compiler gives
// that code the root of its component as its file sees it (JQ.sv, Runtime/Core/type.js scopedView) for the names a type
// of the bundle declares again, and leaves the rest of the code as it is. The change signals stay the derived ones, as
// in Qt. The comparison with Qt is tests/diff/cases/property_override_*.
const test = require('node:test')
const assert = require('node:assert/strict')
const { runtimes } = require('./runtimes')
const { compileQml, load, disposeAll } = require('../bench/lib')

test.after(() => disposeAll())

for(let [name, make] of runtimes){
    test(name + ': the view of a base reads and writes the property of the base, the object the derived one', () => {
        let { jq, types } = make()
        class Base extends types.Item {}
        jq.defineType(Base, { props: { name: 'string', count: 'int' }, qml: 1 })
        class Derived extends Base {}
        jq.defineType(Derived, { props: { name: 'int' }, qml: 1 })
        let obj = new Derived(null)
        obj.name = 7
        let view = jq.sv(obj, Base)
        view.name = 'base value'
        assert.equal(view.name, 'base value')
        assert.equal(obj.name, 7)
        // names the derived type does not declare again are the object's own
        view.count = 3
        assert.equal(obj.count, 3)
        view.$expando = 1
        assert.equal(obj.$expando, 1)
        // a dynamic key, and one view per type
        assert.equal(view['na' + 'me'], 'base value')
        assert.equal(jq.sv(obj, Base), view)
        // the change signal is the derived property's
        assert.equal(view.nameChanged, obj.nameChanged)
    })

    test(name + ': an object of the type itself, or of another type, is its own view', () => {
        let { jq, types } = make()
        class Base extends types.Item {}
        jq.defineType(Base, { props: { name: 'string' }, qml: 1 })
        let plain = new Base(null)
        assert.equal(jq.sv(plain, Base), plain)
        let other = new types.Item(null)
        assert.equal(jq.sv(other, Base), other)
        assert.equal(jq.sv(null, Base), null)
        assert.equal(jq.sv(5, Base), 5)
    })

    test(name + ': a built-in property declared again stays the built-in one for the base', () => {
        let { jq, types } = make()
        class Sized extends types.Item {}
        jq.defineType(Sized, { props: {}, qml: 1 })
        class Derived extends Sized {}
        jq.defineType(Derived, { props: { implicitWidth: 'string' }, qml: 1 })
        let obj = new Derived(null)
        jq.sv(obj, Sized).implicitWidth = 50
        obj.implicitWidth = 'mine'
        assert.equal(jq.sv(obj, Sized).implicitWidth, 50)
        assert.equal(obj.implicitWidth, 'mine')
    })
}

const BASE = `import QtQuick
Item {
    id: root
    property string requestId: "base-initial"
    property int other: 1
    property string shown: "base sees " + root.requestId
    property alias viaAlias: root.requestId
    property bool push: false
    property var log: []
    onRequestIdChanged: root.log.push("base " + requestId)
    function send(value) { root.requestId = value; return requestId }
    function own() { return [requestId, root.requestId, this.requestId, root["request" + "Id"]].join(",") }
    function keep() { return function() { return root.requestId } }
    function bump() { other++; return other }
    Binding { target: root; property: "requestId"; value: "from Binding"; when: root.push }
}
`

const MAIN = `import QtQuick
Item {
    id: main
    property var log: []
    Base {
        id: sender
        objectName: "sender"
        property int requestId: 7
        onRequestIdChanged: main.log.push("derived " + sender.requestId)
    }
    Base { id: plain; objectName: "plain" }
}
`

for(let core of ['sources', undefined]){
    let label = core ? 'Runtime' : 'dist/core.js'

    test(label + ': the code of the base keeps its property, the code outside sees the derived one', () => {
        let { root } = load(compileQml({ 'Main.qml': MAIN, 'Base.qml': BASE }), { core })
        let sender = root.children.find(c => c.objectName === 'sender')
        assert.equal(sender.requestId, 7)
        assert.equal(sender.own(), 'base-initial,base-initial,base-initial,base-initial')
        assert.equal(sender.send('uuid-1'), 'uuid-1')
        assert.equal(sender.requestId, 7)
        assert.equal(sender.shown, 'base sees uuid-1')
        assert.equal(sender.viaAlias, 'uuid-1')
        assert.deepEqual(Array.from(sender.log), ['base uuid-1'])
        // a function the base made keeps the property of the base wherever it is called
        assert.equal(sender.keep()(), 'uuid-1')
        sender.requestId = 42
        assert.equal(sender.own(), 'uuid-1,uuid-1,uuid-1,uuid-1')
        assert.deepEqual(Array.from(root.log), ['derived 42'])
        // a name no derived type declares again is the object's
        assert.equal(sender.bump(), 2)
        assert.equal(sender.other, 2)
        // a Binding of the base writes the property of the base
        sender.push = true
        assert.equal(sender.own(), 'from Binding,from Binding,from Binding,from Binding')
        assert.equal(sender.requestId, 42)
        // an alias of the base written from outside writes the property of the base
        sender.viaAlias = 'by alias'
        assert.equal(sender.own().split(',')[0], 'by alias')
        assert.equal(sender.requestId, 42)
    })

    test(label + ': an object of the base type itself is unchanged', () => {
        let { root } = load(compileQml({ 'Main.qml': MAIN, 'Base.qml': BASE }), { core })
        let plain = root.children.find(c => c.objectName === 'plain')
        assert.equal(plain.send('uuid-2'), 'uuid-2')
        assert.equal(plain.requestId, 'uuid-2')
        assert.equal(plain.$scopedViews, undefined)
    })
}

test('the code goes through the view only for the names a type of the bundle declares again', () => {
    let code = compileQml({ 'Main.qml': MAIN, 'Base.qml': BASE })
    let base = code.slice(code.indexOf('Base.qml'), code.indexOf('Main.qml'))
    assert.match(base, /JQ\.sv\(\$s\[0\],T_Base\)\.requestId/)
    assert.match(base, /JQ\.sv\(this,T_Base\)\.requestId/)
    assert.doesNotMatch(base, /JQ\.sv\([^)]*\)\.other/)
    // the derived document and the code outside are as before
    assert.doesNotMatch(code.slice(code.indexOf('Main.qml')), /JQ\.sv\(/)
})

test('a bundle in which no type declares a property again has no view', () => {
    let code = compileQml({ 'Main.qml': MAIN.replace('property int requestId: 7', 'requestId: "7"'), 'Base.qml': BASE })
    assert.doesNotMatch(code, /JQ\.sv\(|\$ctxType/)
})
