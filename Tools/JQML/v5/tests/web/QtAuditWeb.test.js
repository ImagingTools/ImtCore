const test = require('node:test')
const fs = require('node:fs')
const path = require('node:path')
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
}`, { secureOrigin: true })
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

test('a bundled worker runs without a loose script file', { skip: !playwright() }, async () => {
    const client = await browser()
    try {
        const page = await client.open(`import QtQuick
Item {
    id: root
    property int answer: 0
    WorkerScript {
        id: worker
        source: "work.mjs"
        onMessage: function(messageObject){ root.answer = messageObject }
    }
    Component.onCompleted: worker.sendMessage(4)
}`, { secureOrigin: true, files: { 'work.mjs': 'WorkerScript.onMessage = m => WorkerScript.sendMessage(m * m)' } })
        await page.waitForFunction(() => window.__root.answer === 16, null, { timeout: 5000 })
        assert.deepEqual(page.errors, [])
    } finally {
        await client.close()
    }
})

// Qt 6.8.3, from data/ run qsb --glsl "100 es" -o intensity.frag.qsb intensity.frag
test('ShaderEffect reads a QSB float uniform and updates a WebGL pixel', { skip: !playwright() }, async () => {
    const client = await browser()
    try {
        const page = await client.open(`import QtQuick
Item {
    property alias effect: effect
    ShaderEffect {
        id: effect
        width: 32
        height: 32
        property real intensity: 1
        fragmentShader: "intensity.frag.qsb"
    }
}`, { files: { 'intensity.frag.qsb': fs.readFileSync(path.join(__dirname, 'data/intensity.frag.qsb')) } })
        const result = await page.evaluate(async () => {
            const effect = window.__root.effect
            const gl = effect.$gl
            if(!gl) return effect.log
            const pixel = new Uint8Array(4)
            const read = () => {
                gl.readPixels(1, 1, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, pixel)
                return pixel[0]
            }
            const before = read()
            JQ.batch(() => { effect.intensity = 0 })
            await new Promise(resolve => requestAnimationFrame(resolve))
            return [effect.status, before, read()]
        })
        assert.deepEqual(result, [0, 255, 0])
        assert.deepEqual(page.errors, [])
    } finally {
        await client.close()
    }
})

test('required properties, aliases, URL context and translation markers in compiled QML', { skip: !playwright() }, async () => {
    const client = await browser()
    try {
        const page = await client.open(`import QtQuick
import "sub" as Sub
Item {
    id: root
    property int completions: 0
    property var result
    Sub.Probe { id: probe }
    Component {
        id: factory
        Item {
            id: created
            required property int key
            property alias alternate: created.key
            Component.onCompleted: root.completions++
        }
    }
    Component.onCompleted: {
        const bad = factory.createObject(root)
        const good = factory.createObject(root, {alternate: 7})
        root.result = [bad === null, good.key, root.completions,
            Qt.resolvedUrl("icon.svg", probe.contextItem).toString(),
            QT_TRID_NOOP("hello"), QT_TRANSLATE_NOOP("App", "Hello")]
    }
}`, { files: { 'sub/Probe.qml': 'import QtQuick\nItem { property Item contextItem: Item {} }' } })
        assert.deepEqual(await page.evaluate(() => window.__root.result), [true, 7, 2, 'qrc:/qml/sub/icon.svg', 'hello', 'Hello'])
        assert.deepEqual(page.errors, [])
    } finally {
        await client.close()
    }
})

test('Qt.include shares declarations with a bundled JS file', { skip: !playwright() }, async () => {
    const client = await browser()
    try {
        const page = await client.open(`import QtQuick
import "lib.js" as Lib
Item { property int answer: Lib.calculate() }`, { files: {
            'lib.js': 'Qt.include("math.js"); function calculate(){ return square(5) }',
            'math.js': 'function square(x){ return x * x }',
        } })
        assert.equal(await page.evaluate(() => window.__root.answer), 25)
        assert.deepEqual(page.errors, [])
    } finally {
        await client.close()
    }
})

test('two views display different named Package parts', { skip: !playwright() }, async () => {
    const client = await browser()
    try {
        const page = await client.open(`import QtQuick
import QtQml.Models
Item {
    property alias left: left
    property alias right: right
    DelegateModel {
        id: visual
        model: ["one", "two"]
        delegate: Package {
            id: bundle
            property int sharedValue: 0
            Item { Package.name: "a"; objectName: "A" + modelData; property alias sharedValue: bundle.sharedValue }
            Item { Package.name: "b"; objectName: "B" + modelData; property alias sharedValue: bundle.sharedValue }
        }
    }
    Repeater { id: left; model: visual.parts.a }
    Repeater { id: right; model: visual.parts.b }
}`)
        assert.deepEqual(await page.evaluate(() => [window.__root.left.itemAt(0)?.objectName,
            window.__root.right.itemAt(1)?.objectName]), ['Aone', 'Btwo'])
        assert.deepEqual(await page.evaluate(() => {
            const {left, right} = window.__root
            JQ.batch(() => { left.itemAt(0).sharedValue = 12 })
            JQ.batch(() => { left.model = null })
            return [right.itemAt(0).sharedValue, right.itemAt(1).sharedValue]
        }), [12, 0])
        assert.deepEqual(page.errors, [])
    } finally {
        await client.close()
    }
})

test('SaveFile downloads the selected name and respects a rejected request', { skip: !playwright() }, async () => {
    const client = await browser()
    try {
        const page = await client.open(`import QtQuick
import Qt.labs.platform
import com.imtcore.imtqml 1.0
Item {
    id: root
    property alias dialog: dialog
    property int saves: 0
    FileIO { id: output }
    FileDialog {
        id: dialog
        fileMode: FileDialog.SaveFile
        currentFile: "file:///report"
        defaultSuffix: "txt"
        onAccepted: {
            root.saves++
            output.source = dialog.selectedFile
            output.write("sample")
        }
    }
}`, { files: { 'test.json': JSON.stringify({ typeDirs: [path.resolve(__dirname, '../../../../../Qml/imtqml')] }) } })
        assert.equal(await page.evaluate(() => {
            const root = window.__root
            JQ.batch(() => { root.dialog.open(); root.dialog.reject() })
            return root.saves
        }), 0)
        const [download] = await Promise.all([
            page.waitForEvent('download', { timeout: 5000 }),
            page.evaluate(() => JQ.batch(() => window.__root.dialog.open())),
        ])
        assert.equal(download.suggestedFilename(), 'report.txt')
        assert.equal(fs.readFileSync(await download.path(), 'utf8'), 'sample')
        assert.deepEqual(await page.evaluate(() => [window.__root.saves, window.__root.dialog.folder]), [1, 'file:///'])
        assert.deepEqual(page.errors, [])
    } finally {
        await client.close()
    }
})

test('paused AnimatedImage decodes and displays a requested GIF frame', { skip: !playwright() }, async () => {
    const client = await browser()
    try {
        // Two one-pixel frames with a global black/white palette.
        const gif = Buffer.from('47494638396101000100800000000000ffffff' +
            '21f904000a0000002c0000000001000100000202440100' +
            '21f904000a0000002c00000000010001000002024c01003b', 'hex')
        const page = await client.open(`import QtQuick
AnimatedImage {
    source: "data:image/gif;base64,${gif.toString('base64')}"
    paused: true
}`)
        await page.waitForFunction(() => window.__root.frameCount === 2 && window.__root.$paintUrl.startsWith('data:image/png'), null, { timeout: 5000 })
        const first = await page.evaluate(() => {
            const root = window.__root
            JQ.batch(() => { root.currentFrame = 1 })
            return root.$paintUrl
        })
        await page.waitForFunction(url => window.__root.$paintUrl !== url, first, { timeout: 5000 })
        assert.deepEqual(await page.evaluate(() => [window.__root.currentFrame, window.__root.paused]), [1, true])
        assert.deepEqual(page.errors, [])
    } finally {
        await client.close()
    }
})

test('WorkerScript shares a ListModel by identity and publishes edits only at sync', { skip: !playwright() }, async () => {
    const client = await browser()
    try {
        const page = await client.open(`import QtQuick
import QtQml.WorkerScript
Item {
    id: root
    property alias sourceModel: rows
    property alias worker: worker
    property alias view: view
    property int replies: 0
    property int seen: -1
    ListModel {
        id: rows
        ListElement { label: "first" }
    }
    Repeater {
        id: view
        model: rows
        Item { required property string label }
    }
    WorkerScript {
        id: worker
        source: "edit.js"
        onMessage: function(messageObject){
            root.seen = rows.count
            root.replies++
        }
    }
    Component.onCompleted: worker.sendMessage([rows, rows])
}`, { files: { 'edit.js': `
let saved
WorkerScript.onMessage = message => {
    if(!saved){
        if(message[0] !== message[1]) throw new Error('model identity lost')
        saved = message[0]
        saved.append([{label:'second'}, {label:'third'}])
        saved.get(0).label = 'edited'
    } else {
        if(saved !== message.rows) throw new Error('lost model')
        saved.move(2, 0)
        saved.remove(2)
        saved.sync()
        saved.insert(1, {label:'middle'})
        saved.sync()
    }
    WorkerScript.sendMessage(saved.count)
}` } })
        await page.waitForFunction(() => window.__root.replies === 1, null, { timeout: 5000 })
        assert.equal(await page.evaluate(() => {
            const root = window.__root
            root.worker.sendMessage({ rows: root.sourceModel })
            return root.seen
        }), 1)
        await page.waitForFunction(() => window.__root.replies === 2, null, { timeout: 5000 })
        assert.deepEqual(await page.evaluate(() => {
            const root = window.__root
            return [root.seen, ...[0, 1, 2].map(i => root.view.itemAt(i).label)]
        }), [3, 'third', 'middle', 'edited'])
        assert.deepEqual(page.errors, [])
    } finally {
        await client.close()
    }
})

test('large compiled components yield between batches and complete once, including Loader cancellation', { skip: !playwright() }, async () => {
    const client = await browser()
    try {
        const children = Array.from({ length: 160 }, (_, i) => 'Item { width: ' + i + ' }').join('\n')
        const page = await client.open(`import QtQuick
Item {
    id: root
    property alias loader: loader
    property alias factory: factory
    property int completions: 0
    Component {
        id: factory
        Item {
            property int lastWidth: last.width
            ${children}
            Item { id: last; width: 321 }
            Component.onCompleted: root.completions++
        }
    }
    Loader {
        id: loader
        asynchronous: true
    }
}`, { files: { 'Large.qml': 'import QtQuick\nItem {\n' + children + '\n}' } })
        const result = await page.evaluate(async () => {
            const root = window.__root
            const task = root.factory.incubateObject(root)
            JQ.engine.dispatchPostedEvents()
            const values = [task.status, task.object === null, root.completions]
            task.forceCompletion()
            values.push(task.status, task.object.children.length, task.object.lastWidth, root.completions)
            const loader = root.loader
            JQ.batch(() => { loader.sourceComponent = root.factory })
            await new Promise(resolve => requestAnimationFrame(resolve))
            JQ.engine.dispatchPostedEvents()
            values.push(loader.status, loader.item === null)
            JQ.batch(() => { loader.active = false })
            JQ.batch(() => { loader.source = 'Large.qml'; loader.active = true })
            await new Promise(resolve => requestAnimationFrame(resolve))
            JQ.engine.dispatchPostedEvents()
            values.push(loader.status, loader.item === null)
            JQ.batch(() => { loader.asynchronous = false })
            values.push(loader.status, loader.item?.children.length, root.completions)
            return values
        })
        assert.deepEqual(result, [2, true, 0, 1, 161, 321, 1, 2, true, 2, true, 1, 160, 1])
        assert.deepEqual(page.errors, [])
    } finally {
        await client.close()
    }
})

test('a stale worker sync cannot overwrite newer ListModel edits and the worker recovers', { skip: !playwright() }, async () => {
    const client = await browser()
    try {
        const page = await client.open(`import QtQuick
import QtQml.WorkerScript
Item {
    id: root
    property alias sourceModel: rows
    property alias worker: worker
    property int replies: 0
    ListModel {
        id: rows
        ListElement { label: "initial" }
    }
    WorkerScript {
        id: worker
        source: "conflict.js"
        onMessage: function(messageObject){ root.replies++ }
    }
    Component.onCompleted: worker.sendMessage(rows)
}`, { files: { 'conflict.js': `
let saved
WorkerScript.onMessage = message => {
    if(!saved){
        saved = message
        saved.setProperty(0, 'label', 'old')
    } else if(message === 'flush'){
        saved.sync()
        saved.clear()
        saved.sync()
    } else {
        saved.set(0, {label: saved.get(0).label + '!'})
        saved.sync()
    }
    WorkerScript.sendMessage(true)
}` } })
        await page.waitForFunction(() => window.__root.replies === 1, null, { timeout: 5000 })
        await page.evaluate(() => {
            const root = window.__root
            JQ.batch(() => root.sourceModel.setProperty(0, 'label', 'new'))
            root.worker.sendMessage('flush')
        })
        await page.waitForFunction(() => window.__root.replies === 2, null, { timeout: 5000 })
        assert.equal(await page.evaluate(() => {
            const root = window.__root
            root.worker.sendMessage('retry')
            return root.sourceModel.get(0).label
        }), 'new')
        await page.waitForFunction(() => window.__root.replies === 3, null, { timeout: 5000 })
        assert.equal(await page.evaluate(() => window.__root.sourceModel.get(0).label), 'new!')
        assert.deepEqual(page.errors, [])
    } finally {
        await client.close()
    }
})
