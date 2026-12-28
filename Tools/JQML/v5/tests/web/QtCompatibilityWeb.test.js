const test = require('node:test')
const assert = require('node:assert/strict')
const { browser, playwright } = require('./lib')

function check(name, qml, run){
    test(name, { skip: !playwright() }, async () => {
        const client = await browser()
        try {
            const page = await client.open('import QtQuick\n' + qml)
            await run(page)
            assert.deepEqual(page.errors, [])
        } finally {
            await client.close()
        }
    })
}

check('PinchArea clamps its target and ends the gesture on release', `
Item {
    id: root
    width: 240
    height: 160
    property alias target: card
    property alias area: area
    property string trace: ""
    Rectangle { id: card; width: 20; height: 20 }
    PinchArea {
        id: area
        anchors.fill: parent
        pinch.target: card
        pinch.minimumScale: 0.8
        pinch.maximumScale: 1.5
        pinch.dragAxis: Pinch.XAxis
        pinch.maximumX: 15
        onPinchStarted: root.trace += "s"
        onPinchUpdated: root.trace += "u"
        onPinchFinished: root.trace += "f"
    }
}`, async page => {
    const result = await page.evaluate(() => {
        const root = window.__root
        function send(type, xs){
            const touches = xs.map((clientX, identifier) => new Touch({ target: document.body, identifier, clientX, clientY: 40 }))
            window.dispatchEvent(new TouchEvent(type, { touches, changedTouches: touches, cancelable: true }))
        }
        send('touchstart', [30, 80])
        send('touchmove', [30, 160])
        const values = [root.area.pinch.active, root.target.x, root.target.y, root.target.scale]
        send('touchend', [])
        return values.concat(root.trace, root.area.pinch.active)
    })
    assert.deepEqual(result, [true, 15, 0, 1.5, 'suf', false])
})

check('a DragHandler for the mouse leaves a finger to the list under it', `
ListView {
    id: list
    width: 240
    height: 160
    model: 100
    property int drags: 0
    delegate: Item {
        width: 240
        height: 20
        MouseArea { anchors.fill: parent }
    }
    DragHandler {
        target: null
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        dragThreshold: 5
        grabPermissions: PointerHandler.CanTakeOverFromAnything
        onActiveChanged: if (active) list.drags++
    }
}`, async page => {
    const result = await page.evaluate(() => {
        const list = window.__root
        function touch(type, clientY){
            const point = new Touch({ target: document.body, identifier: 1, clientX: 100, clientY })
            window.dispatchEvent(new TouchEvent(type, { touches: type === 'touchend' ? [] : [point], changedTouches: [point], cancelable: true }))
        }
        function mouse(type, clientY, buttons){
            window.dispatchEvent(new MouseEvent(type, { clientX: 100, clientY, button: 0, buttons, bubbles: true, cancelable: true }))
        }
        touch('touchstart', 120)
        for(let y = 110; y >= 40; y -= 10) touch('touchmove', y)
        const finger = [list.drags, list.contentY > 0]
        touch('touchend', 40)
        list.cancelFlick()
        list.contentY = 0
        mouse('mousedown', 120, 1)
        for(let y = 110; y >= 40; y -= 10) mouse('mousemove', y, 1)
        mouse('mouseup', 40, 0)
        return finger.concat(list.drags, list.contentY)
    })
    assert.deepEqual(result, [0, true, 1, 0])
})

check('MultiPointTouchArea tracks concurrent touches by id and releases slots on cancel', `
MultiPointTouchArea {
    id: area
    width: 240
    height: 160
    minimumTouchPoints: 2
    maximumTouchPoints: 2
    property int canceledCount: 0
    touchPoints: [TouchPoint { id: first }, TouchPoint { id: second }]
    onCanceled: function(points){ area.canceledCount += points.length }
}`, async page => {
    const result = await page.evaluate(() => {
        const area = window.__root
        function send(type, values){
            const touches = values.map(([identifier, clientX]) => new Touch({ target: document.body, identifier, clientX, clientY: 50 }))
            window.dispatchEvent(new TouchEvent(type, { touches, changedTouches: touches, cancelable: true }))
        }
        send('touchstart', [[9, 100], [3, 10]])
        send('touchmove', [[3, 24], [9, 115]])
        const positions = area.touchPoints.map(p => [p.pointId, p.pressed, p.startX, p.previousX, p.x])
        send('touchcancel', [])
        return [positions, area.canceledCount, area.touchPoints.every(p => !p.pressed)]
    })
    assert.deepEqual(result, [[[3, true, 10, 10, 24], [9, true, 100, 100, 115]], 2, true])
})

check('ARIA state, names and ignored flag are updated and cleared', `
Item {
    Accessible.role: Accessible.CheckBox
    Accessible.name: "Receive"
    Accessible.description: "Notifications"
    Accessible.checked: true
}`, async page => {
    assert.deepEqual(await page.evaluate(() => {
        const item = window.__root
        const read = () => ['role', 'aria-label', 'aria-description', 'aria-checked', 'aria-hidden'].map(k => item.$dom.getAttribute(k))
        const before = read()
        JQ.batch(() => {
            item.Accessible.name = ''
            item.Accessible.description = ''
            item.Accessible.checkStateMixed = true
            item.Accessible.ignored = true
        })
        const during = read()
        JQ.batch(() => {
            item.Accessible.checkStateMixed = false
            item.Accessible.checked = false
            item.Accessible.ignored = false
        })
        JQ.types.Accessible.announce('Ready')
        return [before, during, read()]
    }), [['checkbox', 'Receive', 'Notifications', 'true', null],
        ['checkbox', null, null, 'mixed', 'true'], ['checkbox', null, null, 'false', null]])
    await page.waitForFunction(() => document.querySelector('[aria-live="polite"]')?.textContent === 'Ready', null, { timeout: 3000 })
})

const picture = 'data:image/svg+xml,%3Csvg%20xmlns=%22http://www.w3.org/2000/svg%22%20width=%2240%22%20height=%2220%22%3E%3Crect%20width=%2240%22%20height=%2220%22%20fill=%22red%22/%3E%3C/svg%3E'
check('Image clips and retains the old picture during a load and BorderImage updates its slices', `
Item {
    property alias crop: crop
    property alias edge: edge
    Image {
        id: crop
        source: "${picture}"
        sourceClipRect: Qt.rect(10, 4, 12, 8)
        width: 24
        height: 16
        retainWhileLoading: true
    }
    BorderImage {
        id: edge
        source: "${picture}"
        width: 80
        height: 40
        border.left: 4
        border.top: 6
        horizontalTileMode: BorderImage.Repeat
        verticalTileMode: BorderImage.Round
    }
}`, async page => {
    await page.waitForFunction(() => window.__root.crop.status === 1 && window.__root.edge.status === 1, null, { timeout: 3000 })
    const values = await page.evaluate(() => {
        const {crop, edge} = window.__root
        const css = edge.$dom.style
        const before = [crop.implicitWidth, crop.implicitHeight, crop.$clip.style.backgroundPosition,
            css.borderImageSlice, css.borderImageRepeat, css.borderImageSource.includes('svg')]
        const previous = crop.$paintUrl
        JQ.batch(() => {
            edge.border.left = 7
            crop.asynchronous = true
            crop.source = previous.replace('red', 'blue')
        })
        return before.concat(css.borderImageSlice, crop.status, crop.$paintUrl === previous)
    })
    assert.deepEqual(values, [12, 8, '-20px -8px', '6 0 0 4 fill', 'repeat round', true, '6 0 0 7 fill', 2, true])
    await page.waitForFunction(() => window.__root.crop.status === 1 && window.__root.crop.$paintUrl.includes('blue'), null, { timeout: 3000 })
})

check('ShaderEffect reports invalid GLSL and recovers with a new fragment shader', `
ShaderEffect {
    width: 24
    height: 24
    fragmentShader: "void main(){ this_is_invalid; }"
}`, async page => {
    const result = await page.evaluate(() => {
        const effect = window.__root
        const failed = [effect.status, !!effect.log]
        JQ.batch(() => { effect.fragmentShader = 'precision highp float; void main(){ gl_FragColor=vec4(0.,1.,0.,1.); }' })
        const gl = effect.$gl, pixel = new Uint8Array(4)
        gl.readPixels(2, 2, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, pixel)
        return failed.concat(effect.status, effect.log, ...pixel)
    })
    assert.deepEqual(result, [2, true, 0, '', 0, 255, 0, 255])
})

check('GridView animates populated, added, moved, displaced and removed delegates', `
GridView {
    id: view
    width: 200
    height: 100
    cellWidth: 40
    cellHeight: 40
    property int released: 0
    property int populated: 0
    model: ListModel {}
    delegate: Item {
        width: 40
        height: 40
        onScaleChanged: if (scale === 0.5) view.populated++
        Component.onDestruction: view.released++
    }
    populate: Transition { NumberAnimation { property: "scale"; from: 0.5; to: 1; duration: 100 } }
    add: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 100 } }
    move: Transition { NumberAnimation { properties: "x,y"; duration: 100 } }
    displaced: Transition { NumberAnimation { properties: "x,y"; duration: 100 } }
    remove: Transition { NumberAnimation { property: "opacity"; to: 0; duration: 100 } }
}`, async page => {
    const start = await page.evaluate(() => {
        const grid = window.__root
        JQ.batch(() => { grid.model = 2 })
        return [grid.populated, grid.itemAtIndex(0).scale, grid.itemAtIndex(1).scale]
    })
    assert.deepEqual(start, [2, 0.5, 0.5])
    await page.waitForFunction(() => window.__root.itemAtIndex(0).scale === 1)
    const inserted = await page.evaluate(() => {
        const grid = window.__root
        JQ.batch(() => { grid.model = new JQ.types.ListModel(grid) })
        JQ.batch(() => { grid.model.append([{n: 1}, {n: 2}, {n: 3}]) })
        return [grid.count, grid.itemAtIndex(1).opacity]
    })
    assert.deepEqual(inserted, [3, 0])
    await page.waitForFunction(() => window.__root.itemAtIndex(1).opacity === 1 && window.__root.released === 2)
    const moved = await page.evaluate(() => {
        const grid = window.__root
        const first = grid.itemAtIndex(0)
        JQ.batch(() => { grid.model.move(0, 2, 1) })
        return [grid.itemAtIndex(2) === first, first.x, grid.itemAtIndex(0).x]
    })
    assert.deepEqual(moved, [true, 0, 40])
    await page.waitForFunction(() => window.__root.itemAtIndex(2).x === 80 && window.__root.itemAtIndex(0).x === 0)
    assert.deepEqual(await page.evaluate(() => {
        const grid = window.__root
        JQ.batch(() => { grid.model.remove(0) })
        return [grid.released, grid.count, grid.itemAtIndex(0).x]
    }), [2, 2, 40])
    await page.waitForFunction(() => window.__root.released === 3 && window.__root.itemAtIndex(0).x === 0)
})

check('Flickable rounds rebound positions and settles on the boundary', `
Flickable {
    width: 100
    height: 100
    contentHeight: 300
    pixelAligned: true
    property int intermediate: 0
    property int fractional: 0
    onContentYChanged: {
        if (contentY > -37 && contentY < 0) intermediate++
        if (contentY !== Math.round(contentY)) fractional++
    }
    rebound: Transition {
        NumberAnimation { properties: "x,y"; duration: 300; easing.type: Easing.InQuad }
    }
}`, async page => {
    const initial = await page.evaluate(() => {
        const view = window.__root
        JQ.batch(() => { view.contentY = -37; view.returnToBounds() })
        return view.contentY
    })
    assert.equal(initial, -37)
    await page.waitForFunction(() => window.__root.contentY === 0, null, { timeout: 3000 })
    assert.deepEqual(await page.evaluate(() => {
        const view = window.__root
        return [view.intermediate > 0, view.fractional, view.verticalOvershoot]
    }), [true, 0, 0])
})

check('TapHandler distinguishes a real browser double click from separate QtTest clicks', `
Item {
    id: root
    width: 120
    height: 100
    property string trace: ""
    TapHandler {
        onTapped: root.trace += "t" + tapCount
        onSingleTapped: root.trace += "s"
        onDoubleTapped: root.trace += "d"
    }
}`, async page => {
    await page.mouse.dblclick(20, 20)
    assert.equal(await page.evaluate(() => window.__root.trace), 't1st2d')
})

check('ShaderEffect uploads the source item and replaces its texture when the source changes', `
Item {
    width: 120
    height: 100
    property alias effect: shader
    property alias next: green
    Rectangle { id: red; width: 24; height: 24; color: "#ff0000" }
    Rectangle { id: green; width: 24; height: 24; color: "#00ff00" }
    ShaderEffect {
        id: shader
        width: 24
        height: 24
        property var source: red
    }
}`, async page => {
    const pixel = expected => page.waitForFunction(channel => {
        const gl = window.__root.effect.$gl
        const data = new Uint8Array(4)
        gl.readPixels(10, 10, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, data)
        return data[channel] === 255 && data[1 - channel] === 0 && data[3] === 255
    }, expected, { timeout: 5000 })
    await pixel(0)
    await page.evaluate(() => JQ.batch(() => { window.__root.effect.source = window.__root.next }))
    await pixel(1)
})
