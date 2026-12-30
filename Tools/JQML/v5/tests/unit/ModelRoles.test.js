const test = require('node:test')
const assert = require('node:assert/strict')
const { runtimes } = require('./runtimes')

for(const [name, load] of runtimes){
    const { engine, types, jq } = load()
    const { Item, Repeater, ListView, GridView, TableView, Component, ListModel, CalendarModel, SortFilterProxyModel } = types
    test.after(() => engine.stop())

    for(const View of [Repeater, ListView, GridView, TableView]){
        test(name + ': ' + View.name + ' exposes existing roles to in, including null and undefined values', () => {
            let root, view, model
            engine.batch(() => {
                root = new Item(null)
                root.width = root.height = 400
                model = new ListModel(null)
                model.dynamicRoles = true
                model.append({ item: { m_name: 'ProLife' }, empty: null, absentValue: undefined })
                view = new View(root)
                view.width = view.height = 400
                view.model = model
                view.delegate = new Component(null, (parent, ctx) => {
                    let item = new Item(parent)
                    item.width = item.height = 30
                    item.implicitWidth = item.implicitHeight = 30
                    item.roles = ctx.model
                    item.$bind(Item.OBJECTNAME, () => 'item' in ctx.model ? ctx.model.item.m_name : '')
                    item.$bind(Item.ENABLED, () => 'late' in ctx.model)
                    return item
                })
            })
            if(View === TableView) engine.batch(() => view.forceLayout())
            const item = View === TableView ? view.itemAtCell(0, 0) : view.itemAtIndex ? view.itemAtIndex(0) : view.itemAt(0)
            assert.equal(item.objectName, 'ProLife')
            assert.equal('index' in item.roles, true)
            assert.equal('modelData' in item.roles, true)
            assert.equal('empty' in item.roles, true)
            assert.equal('absentValue' in item.roles, true)
            assert.equal('missing' in item.roles, false)
            assert.equal(item.enabled, false)
            engine.batch(() => model.setProperty(0, 'late', undefined))
            assert.equal('late' in item.roles, true)
            assert.equal(item.enabled, false)
            engine.batch(() => model.setProperty(0, 'item', { m_name: 'Puma' }))
            assert.equal(item.objectName, 'Puma')
            engine.batch(() => root.destroy())
            engine.batch(() => model.destroy())
        })
    }

    test(name + ': arrays, counts and proxy models expose the same roles through reads and in', () => {
        let source, proxy
        engine.batch(() => {
            source = new ListModel(null)
            source.append({ item: { m_name: 'Puma' } })
            proxy = new SortFilterProxyModel(null)
            proxy.model = source
        })
        for(const [model, role, value] of [
            [[{ item: null }], 'item', null],
            [['value'], '', 'value'],
            [1, '', 0],
            [proxy, 'item', source.get(0).item],
        ]){
            let root, view
            engine.batch(() => {
                root = new Item(null)
                view = new Repeater(root)
                view.model = model
                view.delegate = new Component(null, (parent, ctx) => {
                    let item = new Item(parent)
                    item.roles = ctx.model
                    return item
                })
            })
            const roles = view.itemAt(0).roles
            assert.equal(roles[role], value)
            assert.equal(role in roles, true)
            assert.equal('missing' in roles, false)
            engine.batch(() => root.destroy())
        }
        engine.batch(() => { proxy.destroy(); source.destroy() })
    })

    test(name + ': membership queries see schema changes without introducing binding dependencies, as in Qt', () => {
        let root, view, source
        engine.batch(() => {
            root = new Item(null)
            source = new ListModel(null)
            source.dynamicRoles = true
            source.append({ name: 'row' })
            view = new Repeater(root)
            view.model = source
            view.delegate = new Component(null, (parent, ctx) => {
                let item = new Item(parent)
                item.roles = ctx.model
                item.$bind(Item.VISIBLE, () => 'item' in ctx.model)
                return item
            })
        })
        const item = view.itemAt(0)
        assert.equal(item.visible, false)
        engine.batch(() => source.set(0, { item: null }))
        assert.equal('item' in item.roles, true)
        assert.equal(item.visible, false)
        engine.batch(() => {
            delete source.$rows[0].item
            source.$notify('change', 0, 1, ['item'])
        })
        assert.equal('item' in item.roles, false)
        assert.equal(item.visible, false)
        engine.batch(() => root.destroy())
    })

    test(name + ': virtual CalendarModel rows and module types support in', () => {
        let calendar
        engine.batch(() => {
            calendar = new CalendarModel(null)
            calendar.from = new Date(2026, 0, 1)
            calendar.to = new Date(2026, 1, 1)
        })
        assert.equal('0' in calendar.$rows, true)
        assert.equal('1' in calendar.$rows, true)
        assert.equal('2' in calendar.$rows, false)
        assert.equal(Symbol.iterator in calendar.$rows, true)
        assert.deepEqual(Array.from(calendar.$rows, row => row.month), [0, 1])
        assert.deepEqual(Array.from(calendar.$rows.map(row => row.month)), [0, 1])
        assert.equal('Item' in jq.ns(''), true)
        assert.equal('MissingType' in jq.ns(''), false)
        engine.batch(() => calendar.destroy())
    })

    test(name + ': CalendarModel initializes bound views and publishes month/year roles', () => {
        let root, calendar, repeater, table
        engine.batch(() => {
            root = new Item(null)
            root.width = root.height = 300
            calendar = new CalendarModel(null)
            calendar.from = new Date(2026, 0, 1)
            calendar.to = new Date(2026, 1, 1)
            const delegate = new Component(null, (parent, ctx) => {
                const item = new Item(parent)
                item.implicitWidth = item.width = 100
                item.implicitHeight = item.height = 30
                item.roles = ctx.model
                return item
            })
            repeater = new Repeater(root)
            repeater.model = calendar
            repeater.delegate = delegate
            table = new TableView(root)
            table.width = table.height = 100
            table.model = calendar
            table.delegate = delegate
        })
        engine.batch(() => table.forceLayout())
        assert.equal(repeater.count, 2)
        assert.equal(repeater.itemAt(1).roles.month, 1)
        assert.equal(table.itemAtCell(0, 0).roles.year, 2026)
        assert.equal('month' in table.itemAtCell(0, 0).roles, true)
        engine.batch(() => { root.destroy(); calendar.destroy() })
    })
}
