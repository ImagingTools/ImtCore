const assert = require('node:assert/strict')
const fs = require('node:fs')
const path = require('node:path')
const test = require('node:test')
const { compilePage, playwright } = require('./lib')

const SKIP = playwright() ? false : 'Playwright required'

// Reuse the QML fixture from the v4 scene test, so both versions exercise the same map,
// WheelHandler, DragHandler, marker MouseArea and pass-through MouseArea setup.
function v4MapFixture(){
    const file = path.resolve(__dirname, '../../../v4/test/map.mjs')
    const source = fs.readFileSync(file, 'utf8')
    const match = /const SOURCE = `([\s\S]*?)`;/m.exec(source)
    if(!match) throw new Error('Could not read the v4 Map fixture')
    return match[1]
}

test('Map input and pointer behavior stays at least as good as the v4 Map scene test', { skip: SKIP }, async () => {
    const compiled = compilePage({ 'Main.qml': v4MapFixture() })
    const browser = await playwright().chromium.launch()
    try {
        const page = await browser.newPage({ viewport: { width:900, height:700 } })
        const errors = []
        page.on('pageerror', error => errors.push(String(error)))
        await page.goto(compiled.url)
        await page.waitForFunction(() => window.__root && window.__root.$children.some(child => child.objectName === 'live'))
        await page.waitForTimeout(100)

        // v4: a Map does not consume input without handlers; the MouseArea below receives clicks.
        await page.mouse.wheel(0, -200)
        await page.mouse.move(100, 75)
        await page.mouse.down()
        await page.mouse.move(160, 105, { steps:5 })
        await page.mouse.up()
        await page.evaluate(() => { window.__root.log.length=0 })
        await page.mouse.click(50, 50)
        let still = await page.evaluate(() => {
            let root = window.__root
            return { log:root.log.slice(), center:[root.$children.find(c=>c.objectName==='still').center.latitude,root.$children.find(c=>c.objectName==='still').center.longitude], zoom:root.$children.find(c=>c.objectName==='still').zoomLevel }
        })
        assert.deepEqual(still.log, ['under'])
        assert.deepEqual(still.center, [50,10])
        assert.equal(still.zoom, 6)

        // The v4 scene harness applies rotationScale directly to angleDelta, but Qt 6.12 applies
        // it to degrees (angleDelta / 8). Keep this check on the Qt behavior.
        await page.mouse.move(500, 100)
        await page.mouse.wheel(0, -200)
        let wheel = await page.evaluate(() => {
            let map=window.__root.$children.find(c=>c.objectName==='live')
            let handler=(map.$handlers || []).find(c=>c.$v && c.$v.includes('zoomLevel'))
            return { zoom:map.zoomLevel, events:map.wheelEvents, angle:map.lastAngle, rotation:handler && handler.rotation }
        })
        assert.deepEqual([wheel.zoom,wheel.events,wheel.angle,wheel.rotation], [6.25,1,240,0.25])
        await page.mouse.wheel(0, 100)
        wheel = await page.evaluate(() => {
            let map=window.__root.$children.find(c=>c.objectName==='live')
            let handler=(map.$handlers || []).find(c=>c.$v && c.$v.includes('zoomLevel'))
            return { zoom:map.zoomLevel, events:map.wheelEvents, angle:map.lastAngle, rotation:handler.rotation }
        })
        assert.deepEqual([wheel.zoom,wheel.events,wheel.angle,wheel.rotation], [6.125,2,-120,0.125])
        await page.evaluate(() => {
            let map=window.__root.$children.find(c=>c.objectName==='live')
            let handler=map.$handlers.find(c=>c.$v.includes('zoomLevel'))
            handler.enabled=false
        })
        await page.mouse.wheel(0, -200)
        assert.equal(await page.evaluate(() => window.__root.$children.find(c=>c.objectName==='live').zoomLevel), 6.125)
        await page.evaluate(() => {
            let map=window.__root.$children.find(c=>c.objectName==='live')
            let handler=map.$handlers.find(c=>c.$v.includes('zoomLevel'))
            handler.enabled=true
            handler.acceptedDevices=2
        })
        await page.mouse.wheel(0, -200)
        assert.equal(await page.evaluate(() => window.__root.$children.find(c=>c.objectName==='live').zoomLevel), 6.125)
        await page.evaluate(() => {
            let map=window.__root.$children.find(c=>c.objectName==='live')
            map.$handlers.find(c=>c.$v.includes('zoomLevel')).acceptedDevices=0x7fffffff
        })
        await page.mouse.move(280, 20)
        await page.mouse.wheel(0, -200)
        assert.equal(await page.evaluate(() => window.__root.$children.find(c=>c.objectName==='live').zoomLevel), 6.125)
        await page.mouse.move(500, 100)
        await page.evaluate(() => { window.__root.$children.find(c=>c.objectName==='live').zoomLevel=29.5 })
        await page.mouse.wheel(0, -1000)
        assert.equal(await page.evaluate(() => window.__root.$children.find(c=>c.objectName==='live').zoomLevel), 30)
        await page.evaluate(() => { window.__root.$children.find(c=>c.objectName==='live').zoomLevel=6 })

        // The MapQuickItem receives a click, while a drag beginning on it is taken by the map handler.
        const marker = await page.evaluate(() => {
            const map=window.__root.$children.find(c=>c.objectName==='live')
            const item=map.mapItems[0], rect=item.$dom.getBoundingClientRect()
            return { x:rect.x+rect.width/2, y:rect.y+rect.height/2 }
        })
        await page.evaluate(() => { window.__root.log.length=0 })
        await page.mouse.click(marker.x, marker.y)
        assert.deepEqual(await page.evaluate(() => window.__root.log.slice()), ['marker'])
        await page.evaluate(() => { window.__root.log.length=0 })

        // v4 DragHandler pans by the pointer delta, and a release ends the gesture.
        const before = await page.evaluate(() => {
            let map=window.__root.$children.find(c=>c.objectName==='live')
            let center={ latitude:map.center.latitude, longitude:map.center.longitude }
            let point=map.fromCoordinate(center,false)
            return { center, point:[point.x,point.y] }
        })
        await page.mouse.move(500, 150)
        await page.mouse.down()
        await page.mouse.move(600, 200, { steps:5 })
        const during = await page.evaluate(() => {
            let map=window.__root.$children.find(c=>c.objectName==='live')
            let handler=(map.$handlers || []).find(c=>c.translation && typeof c.translation.x==='number')
            return { active:handler.active, translation:[handler.translation.x,handler.translation.y], activeTranslation:[handler.activeTranslation.x,handler.activeTranslation.y], persistent:[handler.persistentTranslation.x,handler.persistentTranslation.y] }
        })
        assert.deepEqual(during,{active:true,translation:[100,50],activeTranslation:[100,50],persistent:[100,50]})
        await page.mouse.up()
        const pan = await page.evaluate(center => {
            let map=window.__root.$children.find(c=>c.objectName==='live')
            let moved=map.fromCoordinate(center,false)
            let handler=(map.$handlers || []).find(c=>c.translation && typeof c.translation.x==='number')
            return { moved:[moved.x,moved.y], active:handler && handler.active, translation:handler && [handler.translation.x,handler.translation.y], persistent:[handler.persistentTranslation.x,handler.persistentTranslation.y] }
        }, before.center)
        assert.ok(Math.abs(pan.moved[0] - before.point[0] - 100) < 1)
        assert.ok(Math.abs(pan.moved[1] - before.point[1] - 50) < 1)
        assert.equal(pan.active, false)
        assert.deepEqual(pan.translation,[100,50])
        assert.deepEqual(pan.persistent,[100,50])
        const shortDrag = await page.evaluate(() => {
            let root=window.__root, map=root.$children.find(c=>c.objectName==='live')
            return { translations:root.translations, center:[map.center.latitude,map.center.longitude] }
        })
        await page.mouse.move(500, 150)
        await page.mouse.down()
        await page.mouse.move(504, 153)
        await page.mouse.up()
        assert.deepEqual(await page.evaluate(() => {
            let root=window.__root, map=root.$children.find(c=>c.objectName==='live')
            return { translations:root.translations, center:[map.center.latitude,map.center.longitude] }
        }),shortDrag)
        const movedMarker = await page.evaluate(() => {
            const map=window.__root.$children.find(c=>c.objectName==='live')
            const item=map.mapItems[0], rect=item.$dom.getBoundingClientRect()
            return { x:rect.x+rect.width/2, y:rect.y+rect.height/2 }
        })
        await page.mouse.move(movedMarker.x, movedMarker.y)
        await page.mouse.down()
        await page.mouse.move(movedMarker.x+40, movedMarker.y, { steps:4 })
        await page.mouse.up()
        const markerDrag = await page.evaluate(center => {
            let root=window.__root, map=root.$children.find(c=>c.objectName==='live')
            let point=map.fromCoordinate(center,false)
            let handler=(map.$handlers || []).find(c=>c.translation && typeof c.translation.x==='number')
            return { point:[point.x,point.y], log:root.log.slice(), translation:[handler.translation.x,handler.translation.y], persistent:[handler.persistentTranslation.x,handler.persistentTranslation.y] }
        }, before.center)
        assert.ok(Math.abs(markerDrag.point[0] - before.point[0] - 140) < 1)
        assert.ok(Math.abs(markerDrag.point[1] - before.point[1] - 50) < 1)
        assert.deepEqual(markerDrag.log, [])
        assert.deepEqual(markerDrag.translation,[140,50])
        assert.deepEqual(markerDrag.persistent,[140,50])

        const bearing = await page.evaluate(() => {
            let map=window.__root.$children.find(c=>c.objectName==='live')
            map.bearing=0
            const middle={latitude:map.center.latitude,longitude:map.center.longitude}
            const north=map.toCoordinate({x:map.width/2,y:0},false)
            map.bearing=90
            const east=map.toCoordinate({x:map.width/2,y:0},false)
            const eastPoint=map.fromCoordinate(east,false)
            const start={latitude:map.center.latitude,longitude:map.center.longitude}
            const origin=map.fromCoordinate(start,false)
            map.pan(0,-30)
            const moved=map.fromCoordinate(start,false)
            const alignedCoordinate={latitude:map.center.latitude,longitude:map.center.longitude}
            map.alignCoordinateToPoint(alignedCoordinate,{x:10,y:20})
            const aligned=map.fromCoordinate(alignedCoordinate,false)
            map.bearing=450
            const wrapped=map.bearing
            return { north:[north.latitude>middle.latitude,Math.abs(north.longitude-middle.longitude)<1e-6], east:[east.longitude>middle.longitude,Math.abs(east.latitude-middle.latitude)<1e-6], eastPoint:[eastPoint.x,eastPoint.y], panned:[moved.x-origin.x,moved.y-origin.y], aligned:[aligned.x,aligned.y], wrapped }
        })
        assert.deepEqual(bearing.north,[true,true])
        assert.deepEqual(bearing.east,[true,true])
        assert.ok(Math.abs(bearing.eastPoint[0]-200)<1e-6 && Math.abs(bearing.eastPoint[1])<1e-6)
        assert.ok(Math.abs(bearing.panned[0])<1e-6 && Math.abs(bearing.panned[1]-30)<1e-6)
        assert.ok(Math.abs(bearing.aligned[0]-10)<1e-6 && Math.abs(bearing.aligned[1]-20)<1e-6)
        assert.equal(bearing.wrapped,90)
        assert.deepEqual(errors, [])
    } finally {
        await browser.close()
        compiled.dispose()
    }
})
