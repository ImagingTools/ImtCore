// Run: node --test tests/unit
// WheelHandler (qquickwheelhandler.cpp): the wheel over its parent comes to it before the parent and the items below, and
// it takes it; the rotation is in degrees (an eighth of the angle) times rotationScale, along the orientation, and with a
// property it is added to that property of the target. A disabled handler lets the wheel through; the handler of a
// disabled item still gets it (checked with Qt 6.12, tests/diff/cases/wheelhandler.qml). The layout of the terminal of
// Agentino: a Flickable below a MouseArea whose WheelHandler reports the wheel to the program.
// The cases run on the sources (Runtime/) and on the built runtime the bundles take (dist/core.js).
const test = require('node:test')
const assert = require('node:assert/strict')
const { runtimes } = require('./runtimes')

const ControlModifier = 0x04000000

function geometry(item, x, y, width, height){
    item.x = x
    item.y = y
    item.width = width
    item.height = height
    return item
}

function cases(name, runtime){
    const { engine, Item, MouseArea, delivery, types } = runtime

    // a Flickable with long content, a MouseArea over it with a WheelHandler, and an item whose handler zooms a property
    function scene(){
        delivery.scene.roots.length = 0
        delivery.scene.grabber = null
        delivery.scene.hovered = []
        let window, flick, area, handler, zoomed, zoom
        engine.batch(() => {
            window = geometry(new Item(null), 0, 0, 300, 300)
            flick = geometry(new types.Flickable(window), 0, 0, 200, 200)
            flick.contentWidth = 200
            flick.contentHeight = 1000
            area = geometry(new MouseArea(window), 0, 0, 200, 200)
            handler = new types.WheelHandler(area)
            zoomed = geometry(new Item(window), 210, 0, 80, 80)
            zoom = new types.WheelHandler(zoomed)
            zoom.property = 'opacity'
            zoom.rotationScale = 1 / 1200
        })
        delivery.scene.roots.push(window)
        let events = []
        handler.wheel.connect((event) => events.push(event))
        return { window, flick, area, handler, zoomed, zoom, events }
    }

    test(name + ': the handler takes the wheel of its parent before the items below', () => {
        let { flick, handler, events } = scene()
        assert.equal(delivery.wheel(50, 60, { x: 0, y: -120 }, { x: 0, y: 0 }, 0, 0), true)
        assert.equal(flick.contentY, 0)
        assert.equal(events.length, 1)
        assert.deepEqual([events[0].x, events[0].y, events[0].angleDelta.y, events[0].modifiers], [50, 60, -120, 0])
        assert.equal(handler.rotation, -15)
        assert.equal(handler.active, true)
        delivery.wheel(20, 30, { x: 0, y: 240 }, { x: 0, y: 0 }, 0, ControlModifier)
        assert.equal(events[1].modifiers, ControlModifier)
        assert.equal(handler.rotation, 15)
    })

    test(name + ': the target is the parent, a disabled handler lets the wheel through', () => {
        let { area, handler, events } = scene()
        assert.equal(handler.target, area)
        handler.enabled = false
        delivery.wheel(50, 60, { x: 0, y: -120 }, { x: 0, y: 0 }, 0, 0)
        assert.equal(events.length, 0)
        assert.equal(handler.rotation, 0)
    })

    test(name + ': the handler of a disabled item still gets the wheel', () => {
        let { flick, area, events } = scene()
        area.enabled = false
        assert.equal(delivery.wheel(50, 60, { x: 0, y: -120 }, { x: 0, y: 0 }, 0, 0), true)
        assert.equal(events.length, 1)
        assert.equal(flick.contentY, 0)
    })

    test(name + ': with a property the rotation times rotationScale is added to it', () => {
        let { zoomed, zoom } = scene()
        delivery.wheel(220, 10, { x: 0, y: -120 }, { x: 0, y: 0 }, 0, 0)
        assert.equal(zoom.rotation, -15 / 1200)
        assert.equal(zoomed.opacity, 1 - 15 / 1200)
    })

    test(name + ': a horizontal handler takes the horizontal angle', () => {
        let { handler } = scene()
        handler.orientation = 0x1
        delivery.wheel(50, 60, { x: 80, y: -120 }, { x: 0, y: 0 }, 0, 0)
        assert.equal(handler.rotation, 10)
    })

    test(name + ': the handler is active until activeTimeout passes without a wheel event', async () => {
        let { handler } = scene()
        handler.activeTimeout = 0.02
        delivery.wheel(50, 60, { x: 0, y: -120 }, { x: 0, y: 0 }, 0, 0)
        assert.equal(handler.active, true)
        await new Promise((resolve) => setTimeout(resolve, 60))
        assert.equal(handler.active, false)
    })
}

for(let [name, load] of runtimes) cases(name, load())
