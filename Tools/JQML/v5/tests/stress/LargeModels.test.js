const test = require('node:test')
const assert = require('node:assert/strict')
const { cores, run } = require('./stress')

for(const [name, core] of cores()){
    test(name + ': expand 150000 tree rows before another root and collapse them', () => {
        const env = run(`import QtQuick
import Qt.labs.qmlmodels
Item {
    id: root
    property alias tree: view
    TreeModel {
        id: dataModel
        TableModelColumn { display: "a" }
    }
    TreeView {
        id: view
        model: dataModel
    }
    function fill(n) {
        let children = []
        for(let i = 0; i < n; i++) children.push({ a: i })
        dataModel.rows = [{ a: -1, rows: children }, { a: -2 }]
    }
}`, core)
        try {
            const n = 150000
            env.root.fill(n)
            const view = env.root.tree
            const proxy = view.$proxy
            assert.equal(proxy.$rowCount(), 2)
            view.expand(0)
            assert.equal(proxy.$rowCount(), n + 2)
            assert.equal(view.index(n, 0).row, n - 1)
            assert.equal(view.index(n + 1, 0).row, 1)
            view.collapse(0)
            assert.equal(proxy.$rowCount(), 2)
            assert.deepEqual(env.errors, [])
        } finally {
            env.dispose()
        }
    })

    test(name + ': large model ranges preserve order, count and identity', () => {
        const env = run(`import QtQuick
import Qt.labs.qmlmodels
Item {
    id: root
    property alias model: table
    TableModel {
        id: table
        TableModelColumn { display: "a" }
    }
    function fill(n) {
        let data = []
        for(let i = 0; i < n; i++) data.push({ a: i })
        table.rows = data
    }
}`, core)
        try {
            const n = 150000
            env.root.fill(n + 1)
            const table = env.root.model
            table.moveRow(0, 1, n)
            assert.equal(table.rowCount, n + 1)
            assert.equal(table.getRow(0).a, n)
            assert.equal(table.getRow(n).a, n - 1)
            table.moveRow(1, 0, n)
            for(let i = 0; i <= n; i++) assert.equal(table.getRow(i).a, i)
            const objects = new env.JQ.types.ObjectModel()
            const items = Array.from({ length: n }, () => ({}))
            const last = {}
            objects.append(last)
            objects.$insertItems(0, items)
            objects.move(0, 1, n)
            assert.equal(objects.count, n + 1)
            assert.equal(objects.get(0), last)
            for(let i = 0; i < n; i++) assert.equal(objects.get(i + 1), items[i])
            objects.clear()
            assert.deepEqual(env.errors, [])
        } finally {
            env.dispose()
        }
    })
}
