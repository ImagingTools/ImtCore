const test = require('node:test')
const assert = require('node:assert/strict')
const { runtimes } = require('./runtimes')

// blockSignals of TreeItemModel: CTreeItemModel makes QObject::blockSignals invokable, which other objects are not in Qt.
// TreeViewGql.insertTree of imtcontrols inserts its rows with blocked signals and gives its list the model again.
for(const [name, load] of runtimes){
    const { engine, types } = load()
    const { Item, ListView, Component, ListModel, TreeItemModel } = types
    test.after(() => engine.stop())

    function makeModel(names){
        let model
        engine.batch(() => {
            model = new TreeItemModel(null)
            names.forEach((value, index) => {
                model.insertNewItem(index)
                model.setData('name', value, index)
            })
        })

        return model
    }

    function makeView(model){
        let root, view
        engine.batch(() => {
            root = new Item(null)
            root.width = root.height = 400
            view = new ListView(root)
            view.width = view.height = 400
            view.delegate = new Component(null, (parent, ctx) => {
                let item = new Item(parent)
                item.width = 100
                item.height = 20
                item.$bind(Item.OBJECTNAME, () => String(ctx.model.name))
                return item
            })
            view.model = model
        })
        engine.batch(() => view.forceLayout())

        return { root, view }
    }

    function shownNames(view){
        engine.batch(() => view.forceLayout())
        let names = []
        for(let i = 0; i < view.count; i++) names.push(view.itemAtIndex(i).objectName)

        return names
    }

    // TreeViewGql.forceRefresh
    function giveModelAgain(view){
        engine.batch(() => {
            let temp = view.model
            view.model = null
            view.model = temp
        })
    }

    test(name + ': blockSignals of TreeItemModel returns the previous state; other objects have none, as in Qt', () => {
        let model = makeModel([])
        assert.equal(model.blockSignals(true), false)
        assert.equal(model.blockSignals(true), true)
        assert.equal(model.blockSignals(false), true)
        assert.equal(model.blockSignals(false), false)
        let item, list
        engine.batch(() => {
            item = new Item(null)
            list = new ListModel(null)
        })
        assert.equal(item.blockSignals, undefined)
        assert.equal(list.blockSignals, undefined)
        engine.batch(() => {
            item.destroy()
            list.destroy()
            model.destroy()
        })
    })

    test(name + ': a blocked TreeItemModel changes its rows but emits nothing until it is unblocked', () => {
        let model = makeModel(['root'])
        let modelChanges = 0, countChanges = 0
        engine.connect(model, TreeItemModel.SIGNAL_modelChanged, () => modelChanges++)
        engine.connect(model, ListModel.SIGNAL_countChanged, () => countChanges++)
        model.blockSignals(true)
        engine.batch(() => {
            model.insertNewItem(1)
            model.setData('name', 'child', 1)
            model.setData('name', 'top', 0)
        })
        assert.equal(model.getItemsCount(), 2)
        assert.equal(model.count, 2)
        assert.equal(model.getData('name', 0), 'top')
        assert.equal(modelChanges, 0)
        assert.equal(countChanges, 0)
        model.blockSignals(false)
        engine.batch(() => model.setData('name', 'next', 1))
        assert.equal(modelChanges, 1)
        engine.batch(() => model.destroy())
    })

    test(name + ': rows inserted into a blocked TreeItemModel appear once the view is given the model again', () => {
        let model = makeModel(['root', 'next'])
        const { root, view } = makeView(model)
        assert.deepEqual(shownNames(view), ['root', 'next'])

        model.blockSignals(true)
        engine.batch(() => {
            for(let i = 1; i <= 3; i++){
                model.insertNewItem(i)
                model.setData('name', 'child' + i, i)
            }
            model.setData('name', 'root*', 0)
        })
        model.blockSignals(false)
        assert.deepEqual(shownNames(view), ['root', 'next'])

        giveModelAgain(view)
        assert.deepEqual(shownNames(view), ['root*', 'child1', 'child2', 'child3', 'next'])

        engine.batch(() => model.setData('name', 'child2*', 2))
        assert.deepEqual(shownNames(view), ['root*', 'child1', 'child2*', 'child3', 'next'])
        engine.batch(() => root.destroy())
        engine.batch(() => model.destroy())
    })
}
