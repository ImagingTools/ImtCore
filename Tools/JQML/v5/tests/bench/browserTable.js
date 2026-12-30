// node tests/bench/browserTable.js [rows] [columns]. Includes DOM, layout and frame scheduling.
const assert = require('node:assert/strict')
const { browser } = require('../web/lib')
const { TABLEVIEW_DOC } = require('./tables')
const { stats } = require('./lib')

async function main(){
    const rows = Number(process.argv[2] || 100000)
    const columns = Number(process.argv[3] || 6)
    const client = await browser()
    if(!client) throw new Error('Set JQML_PLAYWRIGHT or install playwright')
    try {
        const page = await client.open(TABLEVIEW_DOC(columns))
        const session = await page.context().newCDPSession(page)
        const heap = async () => {
            await session.send('HeapProfiler.collectGarbage')
            return (await session.send('Runtime.getHeapUsage')).usedSize
        }
        const empty = await heap()
        const result = await page.evaluate(async rows => {
            const frame = () => new Promise(resolve => requestAnimationFrame(resolve))
            const root = window.__root
            const view = root.view
            const start = performance.now()
            root.fill(rows)
            await frame()
            await frame()
            const fill = performance.now() - start
            const snapshot = () => ({
                row: view.topRow, cells: view.$loadedItems.size, elements: document.getElementsByTagName('*').length,
            })
            const first = snapshot()
            const replaceStart = performance.now()
            root.fill(rows, 1)
            await frame()
            await frame()
            const replace = performance.now() - replaceStart
            if(view.model.getRow(0).c0 !== 'r1 c0') throw new Error('row replacement failed')
            root.scrollTo(Math.floor(rows * 0.9) * 36)
            await frame()
            await frame()
            const far = snapshot()
            const times = []
            for(let i = 0; i < 60; i++){
                const before = performance.now()
                root.scrollTo(root.contentY() + 36)
                await frame()
                times.push(performance.now() - before)
            }
            return { fill, replace, first, far, last: snapshot(), times }
        }, rows)
        const { times, ...report } = result
        console.log({ rows, columns, ...report, frame: stats(times), retained: await heap() - empty })
        assert.deepEqual(page.errors, [])
        assert.ok(result.far.row > rows * 0.8)
        assert.ok(result.last.row > result.far.row)
        for(let state of [result.first, result.far, result.last]){
            assert.ok(state.cells > 0 && state.cells < 32 * columns)
        }
    } finally {
        await client.close()
    }
}

main().catch(error => { console.error(error); process.exitCode = 1 })
