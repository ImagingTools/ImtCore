// Bindings at scale: 1 -> 10000, chains, diamonds, dependencies switched by conditions, intended loops (a warning, no
// hang), and signals: storms, connect / disconnect / destroy inside a handler during the emission, 1000 handlers.
const test = require('node:test')
const assert = require('node:assert/strict')
const { cores, run, random, pass } = require('./stress')

const lines = (n, fn) => Array.from({ length: n }, (_, i) => fn(i)).join('\n')

for(let [name, core] of cores()){
    test(name + ': one property read by 10000 bindings', { timeout: 60000 }, () => {
        let { JQ, root, errors } = run(`import QtQuick 2.15
Item {
    id: root
    property int v: 0
    property int sum: 0
    Repeater { id: rep; model: 10000; Item { property int c: root.v + index } }
    property alias rep: rep
}`, core)
        JQ.batch(() => { root.v = 5 })
        assert.equal(root.rep.itemAt(9999).c, 10004)
        assert.deepEqual(errors, [])
    })

    test(name + ': linear binding chains propagate synchronously through 2000 properties', { timeout: 60000 }, () => {
        let { JQ, root, errors } = run(`import QtQuick 2.15
Item {
    id: root
    property int v: 0
${lines(500, i => `    property int p${i}: ${i ? 'p' + (i - 1) : 'v'} + 1`)}
}`, core)
        JQ.batch(() => { root.v = 10 })
        assert.equal(root.p499, 510)
        assert.deepEqual(errors, [])
        let deep = run(`import QtQuick 2.15
Item {
    id: root
    property int v: 0
${lines(2000, i => `    property int p${i}: ${i ? 'p' + (i - 1) : 'v'} + 1`)}
}`, core)
        assert.equal(deep.root.p1999, 2000)
        for(let i = 1; i <= 20; i++){
            deep.JQ.batch(() => {
                deep.root.v = i
                assert.equal(deep.root.p1999, 2000 + i)
            })
        }
        assert.deepEqual(deep.errors, [])
    })

    test(name + ': a wide binding reverses its reads, drops and resubscribes to dependencies', () => {
        const { root, JQ, errors } = run('import QtQuick\nQtObject {}', core)
        const engine = JQ.engine
        const rows = Array.from({ length: 10000 }, () => new JQ.types.QtObject())
        let limit = rows.length
        let calls = 0
        root.$bind(JQ.types.QtObject.OBJECTNAME, () => {
            calls++
            let sum = 0
            for(let i = 0; i < limit; i++){
                sum += rows[i].objectName.length + rows[i].objectName.length
            }
            return String(sum)
        }, null)
        const binding = root.$bindings
        assert.equal(engine.inspect(root).tree.maxDependencies, rows.length)
        rows.reverse()
        rows[0].objectName = 'ab'
        assert.equal(root.objectName, '4')
        assert.equal(calls, 2)
        limit = 1
        engine.runBinding(binding)
        assert.equal(engine.inspect(root).tree.dependencies, 1)
        rows[1].objectName = 'new'
        assert.equal(calls, 3)
        limit = rows.length
        engine.runBinding(binding)
        assert.equal(root.objectName, '10')
        assert.equal(engine.inspect(root).tree.dependencies, rows.length)
        root.objectName = 'done'
        assert.equal(engine.inspect(root).tree.bindings, 0)
        assert.deepEqual(errors, [])
    })

    test(name + ': indexed disconnect respects duplicates, receivers and first-connected order', async () => {
        const { root, JQ, errors } = run('import QtQuick\nItem { signal ping(); signal pong() }', core)
        const a = new JQ.types.QtObject(root)
        const b = new JQ.types.QtObject(root)
        const ping = root.ping
        const observed = []
        function record(){ observed.push(this === a ? 'a' : 'b') }
        ping.connect(a, record)
        const handlers = Array.from({ length: 10000 }, () => () => {})
        for(let fn of handlers) ping.connect(fn)
        ping.connect(b, record)
        ping.connect(a, record)
        for(let i = handlers.length - 1; i >= 0; i--) assert.equal(ping.disconnect(handlers[i]), true)
        assert.equal(ping.disconnect(a, record), true)
        assert.equal(root.ping, ping)
        assert.equal(JQ.engine.inspect(root).tree.facades, 1)
        root.pong()
        assert.equal(root.ping, ping)
        assert.equal(JQ.engine.inspect(root).tree.facades, 2)
        ping()
        assert.deepEqual(observed, ['b', 'a'])
        const link = ping.connect(a, record)
        JQ.engine.unsubscribe(link)
        b.destroy()
        // deleted by the event loop
        await pass(JQ)
        ping()
        assert.deepEqual(observed, ['b', 'a', 'a'])
        assert.equal(ping.disconnect(a, record), true)
        assert.equal(ping.disconnect(a, record), false)
        assert.equal(JQ.engine.inspect(root).tree.inbound, 0)
        assert.deepEqual(errors, [])
    })

    test(name + ': diamonds: d reads b and c, both reading a; d ends right and its handler sees the last value', () => {
        let { JQ, root } = run(`import QtQuick 2.15
Item {
    id: root
    property int a: 0
    property int b: a + 1
    property int c: a * 2
    property int d: b + c
    property var seen: []
    onDChanged: seen.push(d)
}`, core)
        let rnd = random(1)
        for(let i = 0; i < 1000; i++){
            let value = Math.floor(rnd() * 100)
            JQ.batch(() => { root.a = value })
            assert.equal(root.d, value + 1 + value * 2)
            assert.equal(root.seen[root.seen.length - 1], root.d)
        }
    })

    test(name + ': conditional dependencies: the branch not taken does not update the binding', () => {
        let { JQ, root } = run(`import QtQuick 2.15
Item {
    id: root
    property bool flag: false
    property int a: 0
    property int b: 0
    property int evaluations: 0
    property int c: { evaluations++; return flag ? a : b }
}`, core)
        let rnd = random(2)
        for(let i = 0; i < 2000; i++){
            let r = rnd()
            let before = root.evaluations
            if(r < 0.2) JQ.batch(() => { root.flag = !root.flag })
            else if(r < 0.6) JQ.batch(() => { root.a++ })
            else JQ.batch(() => { root.b++ })
            let expected = r < 0.2 || (r < 0.6 ? root.flag : !root.flag) ? 1 : 0
            assert.equal(root.evaluations - before, expected, 'step ' + i)
            assert.equal(root.c, root.flag ? root.a : root.b)
        }
    })

    test(name + ': binding loops warn and end', { timeout: 20000 }, () => {
        let { JQ, root, warnings } = run(`import QtQuick 2.15
Item {
    id: root
    property int a: b + 1
    property int b: a + 1
    property int x: 0
    width: height + 1
    height: width + 1
    onXChanged: x = x + 1
}`, core)
        JQ.batch(() => { root.x = 1 })
        assert.ok(warnings.some(w => /Binding loop detected/.test(w)))
    })

    test(name + ': a storm of 100000 emissions, 1000 handlers of one signal', { timeout: 60000 }, () => {
        let { JQ, root } = run(`import QtQuick 2.15
Item {
    id: root
    signal ping(int x)
    property int count: 0
    onPing: count += x
}`, core)
        for(let i = 0; i < 100000; i++) root.ping(1)
        assert.equal(root.count, 100000)
        let total = 0
        for(let i = 0; i < 1000; i++) root.ping.connect((x) => { total += x })
        root.ping(2)
        assert.equal(total, 2000)
    })

    test(name + ': thousands of distinct signals cross the index threshold in both directions', () => {
        const { JQ, root, dispose } = run('import QtQuick\nItem {}', core)
        const engine = JQ.engine
        const seen = []
        const fn = () => seen.push(1)
        const second = () => seen.push(2)
        const source = new JQ.types.QtObject(root)
        for(let pass = 0; pass < 2; pass++){
            for(let i = 1; i <= 10000; i++) engine.connect(source, i, fn)
            engine.connect(source, 10000, second)
            for(let i = 1; i < 10000; i++){
                engine.disconnect(source, i, fn)
                assert.ok(!engine.hasSubscribers(source, i))
                assert.ok(engine.hasSubscribers(source, 10000))
            }
            engine.emit(source, 10000)
            engine.disconnect(source, 10000, fn)
            engine.disconnect(source, 10000, second)
        }
        assert.deepEqual(seen, [1, 2, 1, 2])
        dispose()
    })

    test(name + ': connect, disconnect and destroy inside a handler while the signal is emitted', async () => {
        let { JQ, root, errors } = run(`import QtQuick 2.15
Item {
    id: root
    signal ping()
    Component { id: c; Item { } }
    function make(){ return c.createObject(root) }
}`, core)
        let order = []
        let late = () => order.push('late')
        let second = () => order.push('second')
        let receiver = root.make()
        let third = function(){ order.push('third') }
        root.ping.connect(() => {
            order.push('first')
            root.ping.connect(late)         // connected during the emission: not called in it (QObject::activate)
            root.ping.disconnect(second)    // disconnected during the emission: not called (Qt 6)
            receiver.destroy()              // deleted later: still called in this emission
        })
        root.ping.connect(second)
        root.ping.connect(receiver, third)
        JQ.batch(() => root.ping())
        assert.deepEqual(order, ['first', 'third'])
        order.length = 0
        // the receiver is deleted by the event loop
        await pass(JQ)
        JQ.batch(() => root.ping())
        assert.deepEqual(order, ['first', 'late'])
        assert.deepEqual(errors, [])
    })
}
