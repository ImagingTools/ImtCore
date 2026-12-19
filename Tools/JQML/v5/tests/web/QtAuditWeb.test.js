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

test('two touch identifiers stay paired across pinch updates and cancellation', { skip: !playwright() }, async () => {
    const client = await browser()
    try {
        const page = await client.open(`import QtQuick
Item {
    width: 300
    height: 300
    property alias gesture: gesture
    property alias square: square
    Rectangle { id: square; width: 10; height: 10 }
    PinchHandler { id: gesture; target: square }
}`)
        const result = await page.evaluate(() => {
            const { gesture, square } = window.__root
            const send = (type, positions) => {
                const touches = positions.map(([identifier, clientX]) => new Touch({ identifier, target: document.body, clientX, clientY: 100 }))
                window.dispatchEvent(new TouchEvent(type, { touches, changedTouches: touches, cancelable: true }))
            }
            send('touchstart', [[1, 50], [2, 100]])
            send('touchmove', [[2, 150], [1, 50]])
            const data = [gesture.active, square.scale, square.x, square.rotation]
            send('touchcancel', [])
            return data.concat(gesture.active)
        })
        assert.deepEqual(result, [true, 2, 25, 0, false])
        assert.deepEqual(page.errors, [])
    } finally {
        await client.close()
    }
})

test('grabToImage rasterizes a rectangle at the requested size', { skip: !playwright() }, async () => {
    const client = await browser()
    try {
        const page = await client.open(`import QtQuick
Item {
    property alias tile: tile
    Rectangle { id: tile; width: 40; height: 30; color: "red" }
}`)
        const result = await page.evaluate(() => new Promise(resolve => {
            if(!window.__root.tile.grabToImage(result => {
                if(!result) return resolve(null)
                const canvas = result.image
                resolve([canvas.width, canvas.height, ...canvas.getContext('2d').getImageData(5, 5, 1, 1).data])
            }, JQ.Qt.size(20, 15))) resolve(false)
        }))
        assert.deepEqual(result, [20, 15, 255, 0, 0, 255])
        assert.deepEqual(page.errors, [])
    } finally {
        await client.close()
    }
})

test('ListView runs separate transition jobs for inserted delegates', { skip: !playwright() }, async () => {
    const client = await browser()
    try {
        const page = await client.open(`import QtQuick
ListView {
    id: view
    width: 200
    height: 200
    model: ListModel {}
    delegate: Rectangle { width: 100; height: 20 }
    add: Transition {
        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 100 }
    }
}`)
        const initial = await page.evaluate(() => {
            const view = window.__root
            JQ.batch(() => {
                view.model.append([{label: 'a'}, {label: 'b'}])
                view.forceLayout()
            })
            return [view.itemAtIndex(0).opacity, view.itemAtIndex(1).opacity]
        })
        assert.deepEqual(initial, [0, 0])
        await page.waitForFunction(() => window.__root.itemAtIndex(0).opacity === 1 && window.__root.itemAtIndex(1).opacity === 1, null, { timeout: 3000 })
        assert.deepEqual(page.errors, [])
    } finally {
        await client.close()
    }
})

test('AnchorAnimation drives the measured position and restores live anchors', { skip: !playwright() }, async () => {
    const client = await browser()
    try {
        const page = await client.open(`import QtQuick
Item {
    id: root
    width: 300
    height: 100
    property alias marker: marker
    Item { id: marker; width: 20; height: 20 }
    states: State {
        name: "open"
        AnchorChanges { target: marker; anchors.right: root.right }
    }
    transitions: Transition { AnchorAnimation { duration: 100 } }
}`)
        assert.equal(await page.evaluate(() => {
            JQ.batch(() => { window.__root.state = 'open' })
            return window.__root.marker.x
        }), 0)
        await page.waitForFunction(() => window.__root.marker.x === 280, null, { timeout: 3000 })
        assert.equal(await page.evaluate(() => {
            JQ.batch(() => { window.__root.width = 320 })
            return window.__root.marker.x
        }), 300)
        assert.deepEqual(page.errors, [])
    } finally {
        await client.close()
    }
})
