// Run: node --test tests/unit
// HoverHandler (qquickhoverhandler.cpp, Qt 6.12), what the diff cases (tests/diff/cases/hoverhandler_full.qml,
// hoverhandler_disabled.qml) cannot check without the frames of a window:
// - it is never active (it takes no grab);
// - disabled, it is left at once; enabled again, it waits for the next move;
// - one put into an item under a pointer that stands still is hovered with the next frame;
// - an item that goes away from under a still pointer leaves its handler with the next frame;
// - the handler of a disabled item is hovered (hover goes into disabled items);
// - what is left goes after the pass, the ancestors first.
// The cases run on the sources (Runtime/) and on the built runtime the bundles take (dist/core.js).
const test = require('node:test')
const assert = require('node:assert/strict')
const { runtimes } = require('./runtimes')

function geometry(item, x, y, width, height){
    item.x = x
    item.y = y
    item.width = width
    item.height = height
    return item
}

function cases(name, runtime){
    const { engine, Item, delivery, types } = runtime

    function scene(){
        delivery.scene.roots.length = 0
        delivery.scene.grabber = null
        delivery.scene.hovered = []
        delivery.scene.hoverHandlers.clear()
        delivery.scene.x = delivery.scene.y = -1
        let window, outer, inner, outerH, innerH
        engine.batch(() => {
            window = geometry(new Item(null), 0, 0, 300, 300)
            outer = geometry(new Item(window), 10, 10, 100, 100)
            outerH = new types.HoverHandler(outer)
            inner = geometry(new Item(outer), 10, 10, 40, 40)
            innerH = new types.HoverHandler(inner)
        })
        delivery.scene.roots.push(window)
        let log = []
        outerH.hoveredChanged.connect(() => log.push('outer ' + outerH.hovered))
        innerH.hoveredChanged.connect(() => log.push('inner ' + innerH.hovered))
        return { window, outer, inner, outerH, innerH, log }
    }

    const move = (x, y) => engine.batch(() => delivery.move(x, y, 0, 0))

    test(name + ': hovered with its parent and ancestors, never active; left after the pass, the ancestors first', () => {
        let { outerH, innerH, log } = scene()
        move(30, 30)
        assert.deepEqual([outerH.hovered, innerH.hovered, outerH.active, innerH.active], [true, true, false, false])
        assert.deepEqual([innerH.point.position.x, innerH.point.position.y, innerH.point.scenePosition.x], [10, 10, 30])
        move(250, 250)
        assert.deepEqual(log, ['inner true', 'outer true', 'outer false', 'inner false'])
        assert.equal(outerH.active, false)
    })

    test(name + ': disabled, the handler is left at once; enabled, it waits for the next move', () => {
        let { innerH, outerH } = scene()
        move(30, 30)
        engine.batch(() => { innerH.enabled = false })
        assert.equal(innerH.hovered, false)
        assert.equal(outerH.hovered, true)
        engine.batch(() => { innerH.enabled = true })
        assert.equal(innerH.hovered, false)
        move(31, 31)
        assert.equal(innerH.hovered, true)
    })

    test(name + ': a handler put into an item under a still pointer is hovered with the next frame', () => {
        let { window } = scene()
        move(250, 250)
        let late
        engine.batch(() => {
            let item = geometry(new Item(window), 200, 200, 100, 100)
            late = new types.HoverHandler(item)
        })
        assert.equal(late.hovered, false)
        engine.flushFrame()
        assert.equal(late.hovered, true)
    })

    test(name + ': an item that goes away from under a still pointer leaves its handler with the next frame', () => {
        let { inner, innerH, outerH } = scene()
        move(30, 30)
        engine.batch(() => { inner.x = 60 })
        assert.equal(innerH.hovered, true)
        engine.flushFrame()
        assert.deepEqual([innerH.hovered, outerH.hovered], [false, true])
    })

    test(name + ': the handler of a disabled item is hovered; the right and the bottom edge are outside', () => {
        let { outer, outerH, innerH } = scene()
        engine.batch(() => { outer.enabled = false })
        move(30, 30)
        assert.deepEqual([outerH.hovered, innerH.hovered], [true, true])
        move(60, 30)
        assert.deepEqual([outerH.hovered, innerH.hovered], [true, false])
        move(110, 30)
        assert.equal(outerH.hovered, false)
        engine.batch(() => { outerH.margin = 2 })
        move(112, 30)
        assert.equal(outerH.hovered, true)
    })
}

for(let [name, load] of runtimes) cases(name, load())
