const test = require('node:test')
const assert = require('node:assert/strict')
const { browser, playwright } = require('./lib')

test('a QML tap updates accessible state, moves an anchor and reparents a child', { skip: !playwright() }, async () => {
    const client = await browser()
    try {
        const page = await client.open(`import QtQuick
Item {
    id: root
    width: 300
    height: 200
    property alias marker: marker
    property alias panel: panel
    property alias inner: inner
    property int taps: 0
    Accessible.role: Accessible.Button
    Accessible.name: "Open"
    TapHandler { onTapped: root.taps++ }
    Item { id: marker; width: 20; height: 20 }
    Item { id: panel; x: 50; width: 50 }
    Item { id: inner }
    states: State {
        name: "open"
        AnchorChanges { target: marker; anchors.right: root.right }
        ParentChange { target: inner; parent: panel; x: 10 }
    }
}`)
        await page.mouse.click(100, 50)
        const result = await page.evaluate(() => {
            const root = window.__root
            JQ.batch(() => { root.state = 'open' })
            const data = [root.taps, root.$dom.getAttribute('role'), root.$dom.getAttribute('aria-label'),
                root.marker.x, root.inner.parent === root.panel, root.inner.x]
            JQ.batch(() => { root.state = '' })
            return data.concat(root.inner.parent === root)
        })
        assert.deepEqual(result, [1, 'button', 'Open', 280, true, 10, true])
        assert.deepEqual(page.errors, [])
    } finally {
        await client.close()
    }
})

test('WorkerScript processes queued structured messages off the page thread', { skip: !playwright() }, async () => {
    const client = await browser()
    try {
        const page = await client.open(`import QtQuick
import QtQml.WorkerScript
Item {
    id: root
    property alias worker: worker
    property int answer: 0
    WorkerScript {
        id: worker
        onMessage: function(messageObject){ root.answer = messageObject.value }
    }
}`)
        await page.evaluate(() => {
            const source = 'WorkerScript.onMessage = m => WorkerScript.sendMessage({value: m.value * 2})'
            const worker = window.__root.worker
            const url = URL.createObjectURL(new Blob([source], { type: 'text/javascript' }))
            JQ.batch(() => { worker.source = url })
            const data = { value: 21 }
            worker.sendMessage(data)
            data.value = 0
        })
        await page.waitForFunction(() => window.__root.answer === 42, null, { timeout: 5000 })
        assert.deepEqual(page.errors, [])
    } finally {
        await client.close()
    }
})

test('a QML DelegateModel supplies a filtered delegate to a ListView', { skip: !playwright() }, async () => {
    const client = await browser()
    try {
        const page = await client.open(`import QtQuick
import QtQml.Models
Item {
    id: root
    property alias view: view
    property alias visual: visual
    DelegateModel {
        id: visual
        model: ["first", "second"]
        groups: [ DelegateModelGroup { name: "selected" } ]
        delegate: Item {
            width: 100
            height: 20
            objectName: modelData
        }
    }
    ListView { id: view; model: visual; width: 100; height: 100 }
}`)
        const result = await page.evaluate(() => {
            const { visual, view } = window.__root
            JQ.batch(() => {
                visual.items.addGroups(1, 'selected')
                visual.filterOnGroup = 'selected'
            })
            return [view.count, view.itemAtIndex(0)?.objectName]
        })
        assert.deepEqual(result, [1, 'second'])
        assert.deepEqual(page.errors, [])
    } finally {
        await client.close()
    }
})
