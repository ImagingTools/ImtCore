// Run: node --test tests/unit
// JS values as models: a new value is compared with the copy of the one set before (QQuickItemView::setModel,
// QQuickRepeater::setModel). The rows may refer to each other and back to themselves: the actions of a row that hold
// the row. Copying and comparing them visits an object once.
const test = require('node:test')
const assert = require('node:assert/strict')
const vm = require('vm')
const { runtimes } = require('./runtimes')

// stops a body that does not end: a timer of the test cannot, the code is synchronous
function limited(body){
    vm.runInNewContext('body()', { body }, { timeout: 5000 })
}

function cases(name, runtime){
    const { engine, Item, types } = runtime
    const { Component } = types
    test.after(() => engine.stop())

    // the values are made with the Object of the runtime: the one of another realm is not a plain object to it
    const inRuntime = (args, body) => runtime.jq.defineType.constructor(...args, body)
    // rows whose two actions hold the row, as a page keeps the buttons of a task
    const cyclicRows = inRuntime(['titles'], `return titles.map(title => {
        let row = { title }
        row.actions = [{ key: 'accept', task: row }, { key: 'reject', task: row }]
        return row
    })`)
    // each level holds the next one twice: 2^60 paths, 61 objects
    const sharedRows = inRuntime(['title'], `let value = { title }
        for(let i = 0; i < 60; i++) value = { left: value, right: value }
        return [value]`)
    // the same content as a ring of count objects
    const ring = inRuntime(['count'], `let nodes = Array.from({ length: count }, () => ({ title: 'a' }))
        nodes.forEach((node, i) => { node.next = nodes[(i + 1) % count] })
        return [nodes[0]]`)

    const views = {
        Repeater: (view) => view.itemAt(0),
        ListView: (view) => view.itemAtIndex(0),
        GridView: (view) => view.itemAtIndex(0),
    }
    for(let type in views){
        const first = views[type]
        function create(){
            let view
            engine.batch(() => {
                view = new types[type](new Item(null))
                view.width = 100
                view.height = 100
                view.delegate = new Component(null, (parent) => {
                    let item
                    engine.batch(() => {
                        item = new Item(parent)
                        item.width = 100
                        item.height = 20
                    })
                    return item
                })
            })
            return view
        }
        const set = (view, model) => limited(() => engine.batch(() => { view.model = model }))

        test(name + ': ' + type + ' takes rows that hold themselves', () => {
            let view = create()
            set(view, cyclicRows(['a', 'b']))
            assert.equal(view.count, 2)
            let item = first(view)
            assert.ok(item)
            // equal content is no change, the delegates stay
            set(view, cyclicRows(['a', 'b']))
            assert.equal(first(view), item)
            // other content is
            set(view, cyclicRows(['c', 'b']))
            assert.notEqual(first(view), item)
        })

        test(name + ': ' + type + ' sees a change written into a row that holds itself', () => {
            let view = create()
            let rows = cyclicRows(['a', 'b'])
            set(view, rows)
            let item = first(view)
            rows[0].title = 'c'
            set(view, rows.slice())
            assert.notEqual(first(view), item)
        })

        test(name + ': ' + type + ' takes rows that share their objects', () => {
            let view = create()
            set(view, sharedRows('a'))
            let item = first(view)
            assert.ok(item)
            set(view, sharedRows('a'))
            assert.equal(first(view), item)
            set(view, sharedRows('b'))
            assert.notEqual(first(view), item)
        })

        test(name + ': ' + type + ' compares rings of different lengths', () => {
            let view = create()
            set(view, ring(2))
            let item = first(view)
            set(view, ring(3))
            assert.equal(first(view), item)
        })
    }
}

for(let [name, load] of runtimes) cases(name, load())
