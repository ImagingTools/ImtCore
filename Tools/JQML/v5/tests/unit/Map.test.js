const test = require('node:test')
const assert = require('node:assert/strict')
const { runtimes } = require('./runtimes')
const { compileQml, load, CORE } = require('../bench/lib')

for(const [name, createRuntime] of runtimes){
    test(name + ': Map clips markers at the viewport edge by default', () => {
        const { engine, types, MouseArea, delivery } = createRuntime()
        let map, source
        engine.batch(() => {
            map = new types.Map()
            map.$dom = { style: {} }
            map.x = 50
            map.width = 100
            map.height = 100
            const marker = new types.MapQuickItem()
            marker.coordinate = map.center
            marker.anchorPoint.x = 60
            source = new MouseArea()
            source.width = 20
            source.height = 20
            marker.sourceItem = source
            map.addMapItem(marker)
        })
        delivery.scene.roots.push(map)
        const hitsMarker = x => delivery.targetsAt(x, 55).some(target => target.item === source)
        try {
            assert.equal(map.$dom.style.overflow, 'hidden')
            assert.equal(hitsMarker(45), false)
            assert.equal(hitsMarker(55), true)

            map.clip = false
            assert.equal(map.$dom.style.overflow, '')
            assert.equal(hitsMarker(45), true)
        } finally {
            delivery.scene.roots.pop()
            map.$destroyNow()
        }
    })
}

const dragScene = compileQml({ 'Main.qml': `
import QtQuick
import QtLocation
Map {
    id: map
    width: 200
    height: 160
    DragHandler {
        target: null
        onTranslationChanged: map.pan(-delta.x, -delta.y)
    }
}
` })

for(const [name, core] of [['Runtime', 'sources'], ['dist/core.js', CORE]]){
    test(name + ': mouse drag pans the map without a MouseArea grabbing the press', () => {
        const { root: map, context, dispose } = load(dragScene, { core })
        const listeners = new Map()
        context.addEventListener = (name, handler) => listeners.set(name, handler)
        context.document = { documentElement: { addEventListener(){} }, hasFocus: () => false }
        try {
            map.$mount({
                appendChild(){},
                style: {},
                getBoundingClientRect: () => ({ left: 0, top: 0 }),
            })
            const mouse = (name, x, y, buttons) => listeners.get(name)({
                clientX: x, clientY: y, button: 0, buttons, preventDefault(){},
            })
            const center = map.center
            mouse('mousedown', 55, 55, 1)
            mouse('mousemove', 75, 65, 1)
            mouse('mousemove', 95, 85, 1)
            mouse('mouseup', 95, 85, 0)
            mouse('mousemove', 110, 110, 0)
            const point = map.fromCoordinate(center)
            assert.ok(Math.abs(point.x - 140) < 1e-8, 'map follows the horizontal drag')
            assert.ok(Math.abs(point.y - 110) < 1e-8, 'map follows the vertical drag')
        } finally {
            dispose()
        }
    })
}
