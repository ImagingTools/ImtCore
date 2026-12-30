// node tests/bench/browserCore.js. BENCH_CORE can point to a previous dist/core.js.
const assert = require('node:assert/strict')
const { playwright } = require('../web/lib')
const { compileQml, CORE } = require('./lib')

const app = compileQml({ 'Main.qml': `import QtQuick
Item {
    id: root
    property int value: 0
    property alias rep: rep
    Repeater {
        id: rep
        model: 1000
        Item { property int result: root.value + index }
    }
    Component { id: factory; QtObject { signal ping() } }
    function make() { return factory.createObject(root) }
    function receive() {}
}` })

async function main(){
    const pw = playwright()
    if(!pw) throw new Error('Set JQML_PLAYWRIGHT or install playwright')
    const browser = await pw.chromium.launch()
    try {
        const page = await browser.newPage()
        const errors = []
        page.on('pageerror', e => errors.push(e.message))
        page.on('console', m => { if(m.type() === 'error') errors.push(m.text()) })
        await page.addScriptTag({ path: process.env.BENCH_CORE || CORE })
        await page.addScriptTag({ content: app })
        await page.evaluate(() => window.dispatchEvent(new Event('load')))
        const times = await page.evaluate(() => {
            const root = window.__root
            const engine = JQ.engine
            const measure = (fn, prepare) => {
                const samples = []
                for(let i = 0; i < 9; i++){
                    if(prepare) prepare()
                    const start = performance.now()
                    fn()
                    if(i >= 2) samples.push(performance.now() - start)
                }
                return samples.sort((a, b) => a - b)[3]
            }
            const fanout = measure(() => {
                for(let i = 0; i < 1000; i++) JQ.batch(() => { root.value++ })
            })
            if(root.rep.itemAt(999).result !== root.value + 999) throw new Error('incomplete fanout')
            const rows = Array.from({ length: 10000 }, () => new JQ.types.QtObject())
            const target = new JQ.types.QtObject()
            const read = () => {
                let total = 0
                for(let row of rows) total += row.objectName.length
                return total
            }
            const make = () => new engine.Binding(target, JQ.types.QtObject.OBJECTNAME, read, null)
            const wide = measure(() => {
                const binding = make()
                engine.evaluate(binding)
                engine.disposeBinding(binding)
            })
            const binding = make()
            engine.evaluate(binding)
            const reverseReads = measure(() => engine.evaluate(binding), () => rows.reverse())
            engine.disposeBinding(binding)
            const sender = root.make()
            const handlers = Array.from({ length: 10000 }, () => () => {})
            const reverseDisconnect = measure(() => {
                for(let i = handlers.length - 1; i >= 0; i--) sender.ping.disconnect(handlers[i])
            }, () => {
                for(let fn of handlers) sender.ping.connect(fn)
            })
            sender.destroy()
            engine.sendPostedEvents()
            return { fanout, wide, reverseReads, reverseDisconnect }
        })
        const session = await page.context().newCDPSession(page)
        const heap = async () => {
            await session.send('HeapProfiler.collectGarbage')
            return (await session.send('Runtime.getHeapUsage')).usedSize
        }
        const churn = n => page.evaluate(count => {
            const root = window.__root
            for(let i = 0; i < count; i++){
                const sender = root.make()
                sender.ping.connect(root, root.receive)
                sender.destroy()
            }
            // the deletes destroy() posts, done as the event loop would
            JQ.engine.sendPostedEvents()
            JQ.engine.flushFrame()
            return root.$inbound?.size ?? root.$inbound?.length ?? 0
        }, n)
        const initial = await churn(2000)
        const before = await heap()
        const inbound = await churn(30000) - initial
        const retained = await heap() - before
        console.log({ medianMs: times, extraInbound: inbound, retainedBytes: retained })
        assert.deepEqual(errors, [])
    } finally {
        await browser.close()
    }
}

main().catch(error => { console.error(error); process.exitCode = 1 })
