const test = require('node:test')
const assert = require('node:assert/strict')
const { cores, run } = require('../stress/stress')

for(const [name, core] of cores()){
    test(name + ': TableModel compares nested values without serializing them', () => {
        const env = run(`import QtQuick
import Qt.labs.qmlmodels
Item {
    id: root
    property int changes: 0
    property alias model: table
    TableModel {
        id: table
        TableModelColumn { display: "a" }
        onRowsChanged: root.changes++
    }
    function assign(x) {
        table.rows = [{a: 1, b: [x]}]
    }
    function invalidBatch() {
        table.rows = [{a: 2}, {b: 3}]
    }
    function reorder() {
        table.rows = [{b: [null], a: 1}]
    }
}`, core)
        try {
            const root = env.root
            root.assign(null)
            const changes = root.changes
            root.reorder()
            assert.equal(root.changes, changes)
            root.assign(NaN)
            assert.ok(Number.isNaN(root.model.getRow(0).b[0]))
            root.assign(NaN)
            assert.equal(root.changes, changes + 1)
            root.assign(undefined)
            assert.equal(root.model.getRow(0).b[0], undefined)
            assert.equal(root.changes, changes + 2)
            root.invalidBatch()
            assert.equal(root.changes, changes + 2)
            assert.equal(root.model.rowCount, 1)
            assert.equal(root.model.getRow(0).a, 1)
            assert.ok(env.warnings.some(warning => warning.includes('expected a property named "a"')))
            assert.deepEqual(env.errors, [])
        } finally {
            env.dispose()
        }
    })
}
