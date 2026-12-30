// Run: node --test tests/unit
// Qt.callLater as QQmlDelayedCallQueue does it: the call is posted to the event loop and runs in a later pass, never in
// the one that asked for it; a call asked for again before it ran runs once, at the end of the queue, with the arguments
// of the last request; a method of an object (a QML method, a signal, a method of a type) is named by its object and is
// dropped once the object is gone, a closure has no guard; an exception of one call does not stop the others.
const test = require('node:test')
const assert = require('node:assert/strict')
const fs = require('fs')
const os = require('os')
const path = require('path')
const { compileQml, load, CORE } = require('../bench/lib')
const { sourcesBundle } = require('../sourcesBundle')

const sourcesCore = path.join(fs.mkdtempSync(path.join(os.tmpdir(), 'jqml-calllater-')), 'sources.js')
fs.writeFileSync(sourcesCore, sourcesBundle())

// a few passes of the event loop (in node a message of a channel may come after a zero timeout)
const tick = () => new Promise((resolve) => setTimeout(resolve, 10))
// Waits until a condition holds; node may run a MessageChannel message after timers, later still under load
async function until(condition){
    let start = Date.now()
    while(!condition() && Date.now() - start < 5000) await new Promise((resolve) => setTimeout(resolve, 1))
}
// Waits for the pass of the calls posted so far: a closure posted after them runs last in it
async function settle(JQ){
    let done = false
    JQ.Qt.callLater(() => { done = true })
    await until(() => done)
}

const APP = compileQml({
    'Main.qml': `import QtQuick 2.15
import "lib.js" as Lib
Item {
    id: root
    property var log: []
    property int count: 0
    property Item other: Item {}
    signal pinged(string what)
    onPinged: root.log.push("pinged " + what)

    property var callback: function(x){ root.log.push("first") }
    function changeCallback(){ root.callback = root.second; return 1 }
    function askCallback(){ Qt.callLater(root.callback, root.changeCallback()) }
    function note(what){ root.log.push(what) }
    function first(){ root.log.push("first") }
    function second(){ root.log.push("second") }
    function fail(){ throw new Error("broken") }
    function chain(){ root.count++; if(root.count < 3) Qt.callLater(root.chain) }

    // the same method three times: once, with the arguments of the last request
    function askNoteThrice(){ Qt.callLater(note, "a"); Qt.callLater(root.note, "b"); Qt.callLater(note, "c") }
    // asked again: the call moves to the end of the queue
    function askReordered(){ Qt.callLater(first); Qt.callLater(second); Qt.callLater(first) }
    function askClosures(){ Qt.callLater(function(){ root.log.push("x") }); Qt.callLater(function(){ root.log.push("y") }) }
    function askFailing(){ Qt.callLater(fail); Qt.callLater(note, "after") }
    function askSignal(){ Qt.callLater(root.pinged, "later") }
    function askTimer(){ Qt.callLater(timer.start); Qt.callLater(otherTimer.start) }
    function askLibrary(){ Qt.callLater(Lib.mark, root) }
    function askBadArgument(){ Qt.callLater(42) }
    function askNothing(){ Qt.callLater() }

    Timer { id: timer; interval: 100000 }
    Timer { id: otherTimer; interval: 100000 }
    property var timers: [timer, otherTimer]
    Timer { id: zero; interval: 0; onTriggered: root.log.push("timer") }
    function postpone(){ zero.interval = 100000; zero.restart(); root.log.push("restarted") }
    function restartBeforeTimer(){ Qt.callLater(root.postpone); zero.start() }
    function askBeforeTimer(){ Qt.callLater(note, "call"); zero.start() }
    function askAfterTimer(){ zero.start(); Qt.callLater(note, "call") }

    Component { id: noteComp; Item { Component.onDestruction: root.count++; function note(what){ root.log.push("item " + what) } } }
    function makeItem(){ return noteComp.createObject(root) }

    // a method of a type read as a value is bound to its object (QObjectMethod)
    ListModel { id: rows }
    property alias rowCount: rows.count
    function askStoredMethod(){ let add = rows.append; Qt.callLater(add, {"v": 1}); Qt.callLater(rows.append, {"v": 2}) }
    function callStoredMethod(){ let start = otherTimer.start; start() }
    function connectMethod(){ root.pinged.connect(rows.clear) }
    function firstRow(){ return rows.get(0).v }
    // an optional chain ends at null: undefined, as in JavaScript
    property var none: null
    function readOptional(){ return String(none?.b.index) + " " + String(none?.b.start) + " " + String(none?.start) }
}`,
    'lib.js': `function mark(root){ root.log.push("library") }`,
})

function app(core){
    let errors = []
    let console = { log(){}, info(){}, debug(){}, warn(){}, error: (...a) => errors.push(a.join(' ')) }
    let result = load(APP, { core, console })
    return { ...result, errors }
}

for(let [name, core] of [['Runtime', sourcesCore], ['dist/core.js', CORE]]){
    test(name + ': Qt.callLater runs in the next pass of the event loop, also when asked outside an update', async () => {
        let { JQ, root, dispose } = app(core)
        root.note('now')
        JQ.Qt.callLater(root.note, 'later')
        assert.deepEqual([...root.log], ['now'])
        JQ.batch(() => root.askClosures())
        assert.deepEqual([...root.log], ['now'])
        await settle(JQ)
        assert.deepEqual([...root.log], ['now', 'later', 'x', 'y'])
        dispose()
    })

    test(name + ': the callback is read before evaluating the arguments', async () => {
        let { JQ, root, dispose } = app(core)
        JQ.batch(() => root.askCallback())
        await settle(JQ)
        assert.deepEqual([...root.log], ['first'])
        dispose()
    })

    test(name + ': updates in microtasks neither dispatch calls nor destroy objects', async () => {
        let { JQ, root, dispose } = app(core)
        let item = root.makeItem()
        JQ.batch(() => {
            JQ.Qt.callLater(root.note, 'first')
            item.destroy()
        })
        await Promise.resolve()
        JQ.batch(() => JQ.Qt.callLater(root.note, 'last'))
        assert.deepEqual([...root.log], [])
        assert.equal(root.count, 0)
        await settle(JQ)
        assert.deepEqual([...root.log], ['last'])
        assert.equal(root.count, 1)
        dispose()
    })

    test(name + ': the same method asked for three times runs once, with the arguments of the last request', async () => {
        let { JQ, root, dispose } = app(core)
        JQ.batch(() => root.askNoteThrice())
        await settle(JQ)
        assert.deepEqual([...root.log], ['c'])
        dispose()
    })

    test(name + ': a call asked for again moves to the end of the queue', async () => {
        let { JQ, root, dispose } = app(core)
        JQ.batch(() => root.askReordered())
        await settle(JQ)
        assert.deepEqual([...root.log], ['second', 'first'])
        dispose()
    })

    test(name + ': the same method of two objects runs for each of them', async () => {
        let { JQ, root, dispose } = app(core)
        let a = root.makeItem(), b = root.makeItem()
        JQ.batch(() => { JQ.Qt.callLater(a.note, 'a'); JQ.Qt.callLater(b.note, 'b') })
        await settle(JQ)
        assert.deepEqual([...root.log], ['item a', 'item b'])
        dispose()
    })

    // QObject::deleteLater posts its delete: the event loop takes it and the delayed calls in the order they were posted
    test(name + ': the call of a method of an object deleted before it is dropped, a closure is not', async () => {
        let { JQ, root, dispose } = app(core)
        let a = root.makeItem()
        JQ.batch(() => {
            a.destroy()
            JQ.Qt.callLater(a.note, 'gone')
            JQ.Qt.callLater(function(){ root.log.push('closure') })
        })
        await settle(JQ)
        assert.deepEqual([...root.log], ['closure'])
        dispose()
    })

    test(name + ': a call asked for before the delete of its object runs, the object is deleted after it', async () => {
        let { JQ, root, dispose } = app(core)
        let a = root.makeItem()
        JQ.batch(() => {
            JQ.Qt.callLater(a.note, 'still here')
            a.destroy()
        })
        assert.equal(a.$f & 1, 0, 'destroy() deletes in a later pass of the event loop')
        await until(() => a.$f & 1)
        assert.deepEqual([...root.log], ['item still here'])
        dispose()
    })

    test(name + ': destroy() asked for twice deletes once, in the next pass', async () => {
        let { JQ, root, dispose } = app(core)
        let a = root.makeItem()
        a.destroy()
        a.destroy()
        assert.equal(root.count, 0)
        await until(() => a.$f & 1)
        await settle(JQ)
        assert.equal(root.count, 1)
        dispose()
    })

    test(name + ': a call posted while the posted calls run comes in the next pass', async () => {
        let { JQ, root, dispose } = app(core)
        JQ.batch(() => root.chain())
        assert.equal(root.count, 1)
        // not in this task, not in its microtasks
        await Promise.resolve()
        assert.equal(root.count, 1)
        let start = Date.now()
        while(root.count < 3 && Date.now() - start < 2000) await tick()
        assert.equal(root.count, 3)
        dispose()
    })

    test(name + ': an exception of one call is reported and the others run', async () => {
        let { JQ, root, errors, dispose } = app(core)
        JQ.batch(() => root.askFailing())
        await settle(JQ)
        assert.deepEqual([...root.log], ['after'])
        assert.equal(errors.length, 1)
        assert.match(errors[0], /Qt\.callLater: broken/)
        dispose()
    })

    test(name + ': a signal is emitted later with the arguments given', async () => {
        let { JQ, root, dispose } = app(core)
        JQ.batch(() => root.askSignal())
        assert.deepEqual([...root.log], [])
        await settle(JQ)
        assert.deepEqual([...root.log], ['pinged later'])
        dispose()
    })

    test(name + ': a method of a type read as a value is bound to its object, as a QObjectMethod', async () => {
        let { JQ, root, dispose } = app(core)
        JQ.batch(() => root.askStoredMethod())
        await settle(JQ)
        assert.equal(root.rowCount, 1, 'one call of the method of the object')
        assert.equal(root.firstRow(), 2, 'with the arguments of the last request')
        JQ.batch(() => root.callStoredMethod())
        assert.equal(root.timers[1].running, true)
        JQ.batch(() => root.connectMethod())
        JQ.batch(() => root.pinged('now'))
        assert.equal(root.rowCount, 0)
        dispose()
    })

    test(name + ': a method name in an optional chain that ends at null reads undefined', () => {
        let { root, dispose } = app(core)
        assert.equal(root.readOptional(), 'undefined undefined undefined')
        dispose()
    })

    test(name + ': a method of a type is called on its object, one call per object', async () => {
        let { JQ, root, dispose } = app(core)
        let timers = root.timers
        JQ.batch(() => root.askTimer())
        assert.deepEqual([...timers].map(timer => timer.running), [false, false])
        await settle(JQ)
        assert.deepEqual([...timers].map(timer => timer.running), [true, true])
        dispose()
    })

    test(name + ': a function of a JavaScript library is called later', async () => {
        let { JQ, root, dispose } = app(core)
        JQ.batch(() => root.askLibrary())
        await settle(JQ)
        assert.deepEqual([...root.log], ['library'])
        dispose()
    })

    test(name + ': a zero timer posted before a delayed call runs first', async () => {
        let { JQ, root, dispose } = app(core)
        JQ.batch(() => root.askAfterTimer())
        await settle(JQ)
        assert.deepEqual([...root.log], ['timer', 'call'])
        dispose()
    })

    test(name + ': a delayed call posted before a zero timer runs first', async () => {
        let { JQ, root, dispose } = app(core)
        JQ.batch(() => root.askBeforeTimer())
        await until(() => root.log.length >= 2)
        assert.deepEqual([...root.log], ['call', 'timer'])
        dispose()
    })

    test(name + ': a posted restart cancels the original timeout', async () => {
        let { JQ, root, dispose } = app(core)
        JQ.batch(() => root.restartBeforeTimer())
        await settle(JQ)
        assert.deepEqual([...root.log], ['restarted'])
        dispose()
    })

    test(name + ': Qt.callLater without a function throws as in Qt', () => {
        let { root, dispose } = app(core)
        assert.throws(() => root.askBadArgument(), /Qt\.callLater: first argument not a function or signal/)
        assert.throws(() => root.askNothing(), /Qt\.callLater: Invalid arguments/)
        dispose()
    })
}
