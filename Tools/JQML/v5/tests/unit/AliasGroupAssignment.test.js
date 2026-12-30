// Run: node --test tests/unit
// `table.cache: 500` where table is an alias of an object and cache is an alias of its type (the tables of the collection
// views: table.cacheBuffer, table.backgroundHeadersColor). The comparison with Qt is tests/diff/cases/alias_group_assignment.
const test = require('node:test')
const assert = require('node:assert/strict')
const { runtimes } = require('./runtimes')
const { compileQml, load, disposeAll } = require('../bench/lib')

test.after(() => disposeAll())

for(let [name, make] of runtimes){
    test(name + ': an alias of the type of the object is assigned, and bound with the writer as its scope', () => {
        let { jq, types } = make()
        class Table extends types.Item {}
        jq.defineType(Table, { props: { base: 'int' }, qml: 1 })
        let inner = new types.Item(null)
        Table.$aliases = Object.assign({}, types.Item.$aliases, { cache: () => [inner, types.Item.WIDTH], gap: () => [inner, types.Item.HEIGHT] })
        for(let [key, target] of [['cache', 'width'], ['gap', 'height']]){
            Object.defineProperty(Table.prototype, key, { get(){ return inner[target] }, set(v){ inner[target] = v }, configurable: true })
        }
        class View extends types.Item {}
        jq.defineType(View, { props: { base: 'int', table: 'var' }, qml: 1 })
        let view = new View(null)
        view.table = new Table(null)
        view.base = 20
        view.table.base = 1000
        jq.subAssign(view, 'table', [['cache', false, 500], ['gap', true, $self => $self.base * 2]], [view])
        assert.equal(inner.width, 500)
        assert.equal(inner.height, 40)
        view.base = 30
        assert.equal(inner.height, 60)
    })

    test(name + ': a name that is neither a property nor an alias is an error', () => {
        let { jq, types } = make()
        class View extends types.Item {}
        jq.defineType(View, { props: { table: 'var' }, qml: 1 })
        let view = new View(null)
        view.table = new types.Item(null)
        let errors = [], error = console.error
        console.error = (...args) => errors.push(args.join(' '))
        try {
            jq.subAssign(view, 'table', [['missing', false, 1], ['toString', false, 1]], [view])
        } finally {
            console.error = error
        }
        assert.equal(errors.length, 2)
        assert.match(errors[0], /non-existent property "missing"/)
        assert.match(errors[1], /non-existent property "toString"/)
    })
}

test('compiled: the document that writes the assignment is the scope of its bindings', () => {
    let app = compileQml({
        'Table.qml': 'import QtQuick\nItem { property int base: 1000; property alias cache: list.cacheBuffer; property alias tint: header.color\n'
            + 'ListView { id: list }\nRectangle { id: header } }',
        'View.qml': 'import QtQuick\nItem { property alias table: t; Table { id: t } }',
        'Main.qml': 'import QtQuick\nView { id: view; property int base: 20; property color menu: "#102030"\ntable.cache: base * 2; table.tint: view.menu }',
    })
    let { root, dispose } = load(app)
    try {
        assert.equal(root.table.cache, 40)
        assert.equal(String(root.table.tint), '#102030')
        root.base = 30
        root.menu = '#405060'
        assert.equal(root.table.cache, 60)
        assert.equal(String(root.table.tint), '#405060')
    } finally {
        dispose()
    }
})
