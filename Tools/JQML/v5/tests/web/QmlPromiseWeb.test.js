const test = require('node:test')
const assert = require('node:assert/strict')
const { browser, playwright } = require('./lib')

test('dynamic QML shares the application queue while browser promises remain microtasks', { skip: !playwright() }, async () => {
    const client = await browser()
    try {
        const page = await client.open(`import QtQuick
Item {
    id: root
    property var trace: []
    function note(value){ root.trace.push(value) }
    function run(){
        let obj = Qt.createQmlObject('import QtQuick; QtObject { function make(){ return Promise.resolve("dynamic") } }', root)
        Qt.callLater(root.note, "later")
        obj.make().then(root.note)
        Promise.resolve("static").then(root.note)
    }
}`)
        const trace = await page.evaluate(async () => {
            const root = window.__root
            JQ.batch(() => root.run())
            await Promise.resolve().then(() => root.note('browser'))
            await new Promise(resolve => JQ.engine.postFunction(resolve))
            return root.trace
        })
        assert.deepEqual(trace, ['browser', 'later', 'dynamic', 'static'])
        assert.deepEqual(page.errors, [])
    } finally {
        await client.close()
    }
})
