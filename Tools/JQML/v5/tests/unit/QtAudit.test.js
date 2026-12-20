const test = require('node:test')
const assert = require('node:assert/strict')
const { runtimes } = require('./runtimes')

for(let [name, load] of runtimes){
    const { jq, Qt, engine, types, Item } = load()
    const { Component, Loader, GridView, FileDialog, TapHandler } = types
    test(name + ': relative paths use the context and Loader refuses a different directory', () => {
        jq.files['sub/Probe.qml'] = Item
        try {
            const context = new Item()
            context.$qmlUrl = 'sub/Probe.qml'
            assert.equal(Qt.$at('Main.qml').resolvedUrl('icon.svg', context), 'qrc:/qml/sub/icon.svg')
            const loader = jq.create(() => {
                let item = new Loader()
                item.source = 'missing/Probe.qml'
                return item
            })
            assert.equal(loader.status, Loader.Error)
            assert.equal(loader.item, null)
            engine.batch(() => { loader.source = 'sub/Probe.qml' })
            assert.equal(loader.status, Loader.Ready)
        } finally {
            delete jq.files['sub/Probe.qml']
        }
    })

    test(name + ': required values are checked before completion and incubation finishes once', () => {
        class Child extends Item {}
        jq.defineType(Child, { props: { key: 'int' } })
        Child.$qmlRequired = ['key']
        const factory = new Component(null, parent => new Child(parent))
        const root = new Item()
        assert.equal(factory.createObject(root), null)
        assert.equal(root.children.length, 0)
        const result = factory.incubateObject(root, { key: 0 }, Qt.Asynchronous)
        assert.equal(result.status, Component.Loading)
        const seen = []
        result.onStatusChanged = status => seen.push(status)
        result.forceCompletion()
        engine.dispatchPostedEvents()
        assert.deepEqual(seen, [Component.Ready])
        assert.equal(result.object.key, 0)
        assert.equal(root.children.length, 1)
        const failed = factory.incubateObject(root, {}, Qt.Synchronous)
        assert.equal(failed.status, Component.Error)
        assert.equal(failed.object, null)
    })

    test(name + ': asynchronous sourceComponent drops superseded work', () => {
        const created = []
        const factory = key => new Component(null, parent => {
            created.push(key)
            return new Item(parent)
        })
        let loader = jq.create(() => {
            const item = new Loader()
            item.asynchronous = true
            item.sourceComponent = factory(1)
            return item
        })
        assert.equal(loader.status, Loader.Loading)
        engine.batch(() => { loader.sourceComponent = factory(2) })
        engine.dispatchPostedEvents()
        assert.deepEqual(created, [2])
        assert.equal(loader.status, Loader.Ready)
    })

    test(name + ': a save request supplies a name and a suffix before accepted', () => {
        const dialog = new FileDialog()
        let result
        engine.batch(() => {
            dialog.fileMode = FileDialog.SaveFile
            dialog.currentFile = 'file:///logs/server'
            dialog.defaultSuffix = 'txt'
            dialog.accepted.connect(() => { result = [dialog.file, dialog.folder, dialog.selectedFile] })
            dialog.open()
        })
        assert.deepEqual(result, ['file:///logs/server.txt', 'file:///logs', 'file:///logs/server.txt'])
    })

    test(name + ': grid positioning respects the viewport and inline header', () => {
        const view = jq.create(() => {
            let grid = new GridView()
            grid.width = grid.height = 200
            grid.model = 100
            grid.header = new Component(null, parent => {
                const header = new Item(parent)
                header.height = 25
                return header
            })
            grid.delegate = new Component(null, parent => new Item(parent))
            return grid
        })
        assert.equal(view.headerItem.height, 25)
        view.positionViewAtIndex(12, GridView.Center)
        assert.equal(view.contentY, 550)
        view.positionViewAtIndex(12, GridView.Contain)
        assert.equal(view.contentY, 550)
        view.positionViewAtBeginning()
        assert.equal(view.contentY, -25)
    })

    test(name + ': visible children, containment and tap cancellation', () => {
        let root = new Item(), child = new Item(root)
        root.width = root.height = 100
        assert.equal(root.visibleChildren.length, 1)
        child.visible = false
        assert.equal(root.visibleChildren.length, 0)
        root.containmentMask = { contains: p => p.x < 10 }
        assert.equal(root.contains(Qt.point(22, 8)), false)
        const tap = new TapHandler(root)
        let taps = 0
        tap.tapped.connect(() => taps++)
        for(let distance of [2, 60]){
            assert.ok(tap.$press(5, 5, 5, 5, 1, 0))
            tap.$drag(5 + distance, 5, 1, 0)
            tap.$end(false, 5 + distance, 5)
        }
        assert.equal(taps, 1)
        assert.equal(tap.pressed, false)
    })
}

for(let [name, load] of runtimes){
    const { jq, types, engine, Item } = load()
    test(name + ': delegate groups filter a view and track a moved row', () => {
        const source = new types.ListModel()
        source.append([{ label: 'a' }, { label: 'b' }, { label: 'c' }])
        const model = new types.DelegateModel()
        const selected = new types.DelegateModelGroup()
        selected.name = 'selected'
        model.groups = [selected]
        model.model = source
        model.delegate = new types.Component(null, (parent, ctx) => {
            const item = new Item(parent)
            item.objectName = ctx.$row.label
            return item
        })
        model.items.addGroups(1, 'selected')
        model.filterOnGroup = 'selected'
        const root = new Item()
        const view = jq.create(() => {
            const repeater = new types.Repeater(root)
            repeater.model = model
            return repeater
        })
        assert.equal(view.count, 1)
        assert.equal(view.itemAt(0).objectName, 'b')
        engine.batch(() => source.move(1, 0, 1))
        assert.equal(model.modelIndex(0).row, 0)
        assert.equal(selected.get(0).model.label, 'b')
        engine.batch(() => selected.remove(0))
        assert.equal(view.count, 0)
        assert.equal(model.items.count, 3)
    })

    test(name + ': spring integrates 16ms steps and completes at the target', () => {
        const item = new Item()
        const spring = jq.create(() => {
            const animation = new types.SpringAnimation()
            animation.target = item
            animation.property = 'x'
            animation.to = 100
            animation.spring = 2
            animation.damping = 0.2
            return animation
        })
        spring.start()
        spring.$setCurrentTime(15)
        assert.equal(item.x, 0)
        spring.$setCurrentTime(16)
        assert.equal(item.x, 3.2)
        spring.complete()
        assert.equal(item.x, 100)
        assert.equal(spring.running, false)
    })
}

for(let [name, load] of runtimes){
    const { jq, types, engine, Item } = load()
    test(name + ': DelegateModel follows the selected subtree and responds to row changes', () => {
        const source = jq.create(() => {
            const tree = new types.TreeModel()
            const column = new types.TableModelColumn()
            column.display = 'label'
            tree.columns = [column]
            tree.rows = [{label: 'root', rows: [{label: 'branch', rows: [{label: 'leaf'}]}]}, {label: 'other'}]
            return tree
        })
        const model = new types.DelegateModel()
        model.model = source
        assert.equal(model.count, 2)
        assert.equal(model.items.get(0).model, 'root')
        model.rootIndex = model.modelIndex(0)
        assert.equal(model.count, 1)
        assert.equal(model.modelIndex(0).parent.internalPointer, model.rootIndex.internalPointer)
        model.rootIndex = model.modelIndex(0)
        assert.equal(model.parentModelIndex().data(), 'root')
        assert.equal(model.items.get(0).model, 'leaf')
        const row = source.getRow(model.modelIndex(0))
        row.label = 'second'
        source.appendRow(model.rootIndex, row)
        assert.equal(model.count, 2)
        source.appendRow(row)
        assert.equal(model.count, 2)
        source.removeRow(model.modelIndex(0))
        assert.equal(model.modelIndex(0).data(), 'second')
        model.rootIndex = model.parentModelIndex()
        assert.equal(model.modelIndex(0).data(), 'branch')
        model.model = null
        source.appendRow(row)
        assert.equal(model.count, 0)
    })

    test(name + ': persistedItems keeps the same ListView delegate across scrolling and a source move', () => {
        const source = new types.ListModel()
        source.append(Array.from({ length: 100 }, (_, i) => ({ label: 'row' + i })))
        const model = new types.DelegateModel()
        model.model = source
        model.items.addGroups(1, 'persistedItems')
        model.delegate = new types.Component(null, parent => {
            const item = new Item(parent)
            item.height = 20
            return item
        })
        const view = jq.create(() => {
            const list = new types.ListView()
            list.width = 120
            list.height = 80
            list.cacheBuffer = 0
            list.model = model
            return list
        })
        const saved = view.itemAtIndex(1)
        saved.objectName = 'local state'
        engine.batch(() => view.positionViewAtEnd())
        assert.equal(view.itemAtIndex(1), null)
        engine.batch(() => source.move(1, 2, 1))
        engine.batch(() => view.positionViewAtBeginning())
        assert.ok(view.itemAtIndex(2) === saved)
        assert.equal(saved.objectName, 'local state')
        engine.batch(() => view.positionViewAtEnd())
        engine.batch(() => model.persistedItems.remove(0))
        engine.batch(() => view.positionViewAtBeginning())
        assert.ok(view.itemAtIndex(2) !== saved)
    })

    test(name + ': missing required roles reject a delegate, false and zero remain valid', () => {
        class Child extends Item {}
        jq.defineType(Child, { props: { flag: 'bool', rank: 'int' } })
        Child.$qmlRequired = ['flag', 'rank']
        const root = new Item()
        const view = jq.create(() => {
            const repeater = new types.Repeater(root)
            repeater.model = [{ flag: false }]
            repeater.delegate = new types.Component(null, parent => new Child(parent))
            return repeater
        })
        assert.equal(view.itemAt(0), null)
        engine.batch(() => { view.model = [{ flag: false, rank: 0 }] })
        assert.equal(view.itemAt(0).flag, false)
        assert.equal(view.itemAt(0).rank, 0)
    })
}
