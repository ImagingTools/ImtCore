// node --expose-gc tests/bench/largeModels.js [row count]
const { compileQml, load, stats } = require('./lib')
const assert = require('node:assert/strict')
const count = Number(process.argv[2] || 100000)
const app = compileQml({ 'Main.qml': `import QtQuick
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
        for(let i = 0; i < n; i++) data.push({ a: i, b: "row" + i, c: i * 2, d: i + 1 })
        table.rows = data
    }
}` })
const env = load(app)
const model = env.root.model
function heap(){
    global.gc()
    return process.memoryUsage().heapUsed
}
function timed(fn){
    const start = performance.now()
    fn()
    return performance.now() - start
}
const base = heap()
const fill = timed(() => env.root.fill(count))
const retained = heap() - base
const repeat = stats(Array.from({ length: 5 }, () => timed(() => env.root.fill(count)))).median
assert.equal(model.rowCount, count)
console.log({ count, fill, repeat, retained })
const move = timed(() => model.moveRow(0, 1, count - 1))
assert.equal(model.getRow(0).a, count - 1)
assert.equal(model.getRow(count - 1).a, count - 2)
console.log({ move })
env.dispose()
