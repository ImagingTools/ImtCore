const assert = require('node:assert/strict')
const test = require('node:test')
const { browser, compilePage, playwright } = require('./lib')

const SKIP = playwright() ? false : 'no Playwright (npm install playwright, or JQML_PLAYWRIGHT=<path>)'
const QML = `
import QtQuick
import QtLocation
import QtPositioning
Map {
    id: map
    width: 400
    height: 300
    plugin: Plugin {
        name: "osm"
        PluginParameter { name: "osm.mapping.custom.host"; value: "https://tiles.example.com/maps/{z}/{x}/{y}.png" }
    }
    center { latitude:59.91; longitude:10.75 }
    zoomLevel: 8
    MapCircle { center { latitude:59.91; longitude:10.75 }; radius: 30000; color: "#804080c0"; border.width: 2; border.color: "black" }
    MapPolygon {
        path: [QtPositioning.coordinate(59.7, 10.5), QtPositioning.coordinate(60.0, 10.6), QtPositioning.coordinate(59.8, 11.0)]
        color: "green"
    }
    MapQuickItem {
        id: pin
        coordinate { latitude:59.7; longitude:10.5 }
        sourceItem: Rectangle { width: 8; height: 8; color: "red" }
    }
}
`

test('MapPolyline edits match Qt and fitting a large route does not exhaust the argument stack', { skip: SKIP }, async () => {
    const client = await browser()
    try {
        const page = await client.open(`import QtQuick
import QtLocation
Map {
    width: 640; height: 480
    MapPolyline { line.width: 2 }
}`)
        const result = await page.evaluate(() => {
            const map = window.__root, route = map.mapItems[0]
            const a = { latitude: 1, longitude: 2 }, b = { latitude: 3, longitude: 4 }
            route.path = [a, b]
            route.insertCoordinate(9, a)
            route.addCoordinate({ latitude: 200, longitude: 1 })
            route.addCoordinate(a)
            route.removeCoordinate(a)
            const edits = [route.pathLength(), route.coordinateAt(0).latitude, route.containsCoordinate(b)]
            route.replaceCoordinate(1, a)
            route.removeCoordinate(0)
            edits.push(route.pathLength(), route.coordinateAt(0).latitude, route.containsCoordinate(b))
            route.path = Array.from({ length: 160001 }, (_, i) => ({ latitude: 50 + i / 160000, longitude: 10 + i / 80000 }))
            map.fitViewportToMapItems()
            const fit = [map.center.longitude, map.center.latitude, map.zoomLevel]
            map.bearing = 35
            const projected = []
            const ctx = { save(){}, restore(){}, beginPath(){}, stroke(){},
                moveTo(x, y){ projected.push([x, y]) }, lineTo(x, y){ this.last = [x, y] } }
            map.$paintMapItems(ctx, 640, 480)
            projected.push(ctx.last)
            const expected = [0, 160000].map(i => {
                const p = map.fromCoordinate(route.coordinateAt(i), false)
                return [p.x, p.y]
            })
            return { edits, fit, projected, expected }
        })
        assert.deepEqual(result.edits, [2, 1, true, 1, 1, false])
        assert.equal(result.fit[0], 11)
        assert.ok(result.fit[1] > 50 && result.fit[1] < 51 && result.fit[2] > 0)
        result.expected.forEach((point, i) => point.forEach((n, j) => assert.ok(Math.abs(n - result.projected[i][j]) < 1e-8)))
        assert.deepEqual(page.errors, [])
    } finally {
        await client.close()
    }
})

test('Map draws cached tiles and redraws vectors after center and zoom changes', { skip: SKIP }, async () => {
    const png = Buffer.from('iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVQIHWP4z8DwHwAFgAI/ScL+nAAAAABJRU5ErkJggg==', 'base64')
    const compiled = compilePage({ 'Main.qml': QML })
    const browser = await playwright().chromium.launch()
    try {
        const page = await browser.newPage({ viewport: { width: 400, height: 300 } })
        const errors = []
        const tiles = []
        page.on('pageerror', error => errors.push(String(error)))
        await page.route('https://tiles.example.com/**', route => {
            tiles.push(route.request().url())
            return route.fulfill({ status: 200, contentType: 'image/png', body: png })
        })
        await page.goto(compiled.url)
        await page.waitForFunction(() => window.__root && window.__root.mapReady && document.querySelector('canvas')?.width > 0)
        await page.waitForFunction(() => [...JQ.types.Map.tiles.values()].every(entry => entry.image.complete && entry.image.naturalWidth))
        const before = await page.evaluate(() => {
            const map = window.__root
            const canvas = map.$canvas
            return { image: canvas.toDataURL(), alpha: Array.from(canvas.getContext('2d').getImageData(200, 70, 1, 1).data), zoom: map.zoomLevel, center: [map.center.latitude, map.center.longitude], pixel: Array.from(canvas.getContext('2d').getImageData(200, 150, 1, 1).data), coord: map.toCoordinate({ x: 200, y: 150 }, false) }
        })
        await page.screenshot({ path: '/tmp/jqml-v5-map.png' })
        await page.evaluate(() => { window.__root.zoomLevel = 10; window.__root.bearing = 45; window.__root.pan(20, -10) })
        await page.waitForTimeout(100)
        const after = await page.evaluate(() => {
            const map = window.__root
            const canvas = map.$canvas
            return { image: canvas.toDataURL(), zoom: map.zoomLevel, center: [map.center.latitude, map.center.longitude], pixel: Array.from(canvas.getContext('2d').getImageData(200, 150, 1, 1).data), coord: map.toCoordinate({ x: 200, y: 150 }, false) }
        })
        for(let [index, value] of [159, 64, 96, 255].entries()) assert.ok(Math.abs(before.alpha[index]-value)<=1, 'QML alpha color blends with the tile')
        assert.deepEqual(errors, [])
        assert.ok(tiles.length > 0, 'requested OSM tiles')
        assert.notDeepEqual(before.center, after.center)
        assert.notDeepEqual(before.coord, after.coord)
        assert.notEqual(before.image, after.image, 'the vector map layer was redrawn')
        assert.equal(after.zoom, 10)
        assert.ok(tiles.some(url => url.includes('/8/')))
        assert.ok(tiles.some(url => url.includes('/10/')))
        const markerState = await page.evaluate(async () => {
            const map = window.__root
            const marker = map.mapItems.find(item => item instanceof JQ.types.MapQuickItem)
            marker.coordinate = { latitude: 200, longitude: 0 }
            await new Promise(resolve => setTimeout(resolve, 40))
            const invalid = [marker.visible, marker.$culled]
            marker.coordinate = { latitude: 59.7, longitude: 10.5 }
            await new Promise(resolve => setTimeout(resolve, 40))
            return { invalid, restored: [marker.visible, marker.$culled] }
        })
        assert.deepEqual(markerState.invalid, [true, true])
        assert.deepEqual(markerState.restored, [true, false])
    } finally {
        await browser.close()
        compiled.dispose()
    }
})

test('two maps share pending tiles; disposal releases map references and cached tiles are reused', { skip: SKIP }, async () => {
    const map = (id, x) => `Map {
        id:${id}; x:${x}; width:400; height:300
        plugin: tilesPlugin
        center:QtPositioning.coordinate(50,10); zoomLevel:8
    }`
    const source = `import QtQuick
import QtLocation
import QtPositioning
Item {
    width:800; height:300
    property alias first:first
    property alias second:second
    Plugin { id:tilesPlugin; name:"osm"
        PluginParameter { name:"osm.mapping.custom.host"; value:"https://tiles.example.com/shared/{z}/{x}/{y}.png" }
    }
    ${map('first',0)}
    ${map('second',400)}
}`
    const compiled = compilePage({ 'Main.qml':source })
    const browser = await playwright().chromium.launch()
    try {
        const page = await browser.newPage({viewport:{width:800,height:300}})
        const requests=[]
        const png=Buffer.from('iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVQIHWP4z8DwHwAFgAI/ScL+nAAAAABJRU5ErkJggg==','base64')
        await page.route('https://tiles.example.com/**',async route=>{
            requests.push(route.request().url())
            // Both maps subscribe before the same request completes.
            await new Promise(resolve=>setTimeout(resolve,30))
            await route.fulfill({status:200,contentType:'image/png',body:png})
        })
        await page.goto(compiled.url)
        await page.waitForFunction(()=>{
            const root=window.__root
            return root && [root.first,root.second].every(map=>map.$canvas.getContext('2d').getImageData(200,150,1,1).data[0]===255)
        })
        assert.equal(new Set(requests).size,requests.length,'one request per shared tile')
        const count=requests.length
        await page.evaluate(()=>{window.__root.second.bearing=45;window.__root.second.bearing=0})
        await page.waitForTimeout(50)
        // Turning may request extra edge tiles, but none already in the cache should be requested again.
        assert.equal(new Set(requests).size,requests.length)
        assert.ok(count>0)
        const state=await page.evaluate(async()=>{
            const root=window.__root, first=root.first
            first.destroy()
            await new Promise(resolve=>setTimeout(resolve,30))
            return { retained:[...JQ.types.Map.tiles.values()].some(entry=>entry.users.has(first)), live:[...JQ.types.Map.tiles.values()].some(entry=>entry.users.has(root.second)), size:JQ.types.Map.tiles.size }
        })
        assert.equal(state.retained,false)
        assert.equal(state.live,true)
        assert.ok(state.size<=256)
    } finally { await browser.close(); compiled.dispose() }
})

test('OSM attribution is visible by default and respects copyrightsVisible', { skip: SKIP }, async () => {
    const source=QML.replace('PluginParameter { name: "osm.mapping.custom.host"; value: "https://tiles.example.com/maps/{z}/{x}/{y}.png" }','')
    const compiled=compilePage({'Main.qml':source})
    const browser=await playwright().chromium.launch()
    try {
        const page=await browser.newPage()
        const png=Buffer.from('iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVQIHWP4z8DwHwAFgAI/ScL+nAAAAABJRU5ErkJggg==','base64')
        await page.route('https://tile.openstreetmap.org/**', route=>route.fulfill({status:200,contentType:'image/png',body:png}))
        await page.goto(compiled.url)
        const credit=page.locator('.jq2-map-attribution')
        await credit.waitFor({state:'visible'})
        assert.equal(await credit.textContent(),'© OpenStreetMap contributors')
        await page.evaluate(()=>window.__root.copyrightsVisible=false)
        await credit.waitFor({state:'hidden'})
        await page.evaluate(()=>window.__root.copyrightsVisible=true)
        await credit.waitFor({state:'visible'})
    } finally { await browser.close(); compiled.dispose() }
})

test('removing a map shape repaints the canvas and a zero-width line is invisible', { skip: SKIP }, async () => {
    const source = `import QtQuick
import QtLocation
import QtPositioning
Map {
    id: map; width:300; height:200
    center: QtPositioning.coordinate(51.5073, -0.1277); zoomLevel:8
    MapPolyline { id: shape; path:[QtPositioning.coordinate(51.5073,-0.2), QtPositioning.coordinate(51.5073,0)]; line.color:"red"; line.width:3 }
}`
    const compiled = compilePage({ 'Main.qml': source })
    const browser = await playwright().chromium.launch()
    try {
        const page = await browser.newPage({ viewport: { width:300, height:200 } })
        await page.goto(compiled.url)
        await page.waitForFunction(() => window.__root && document.querySelector('canvas')?.width > 0)
        const state = await page.evaluate(async () => {
            const map = window.__root, shape = map.mapItems[0], canvas = map.$canvas
            const pixel = () => Array.from(canvas.getContext('2d').getImageData(150,100,1,1).data)
            await new Promise(resolve => setTimeout(resolve, 30))
            const drawn = pixel()
            shape.line.width = 0
            await new Promise(resolve => setTimeout(resolve, 30))
            const zeroWidth = pixel()
            shape.line.width = 3
            await new Promise(resolve => setTimeout(resolve, 30))
            map.removeMapItem(shape)
            await new Promise(resolve => setTimeout(resolve, 30))
            return { drawn, zeroWidth, removed: pixel(), count: map.mapItems.length }
        })
        assert.ok(state.drawn[0] > 200 && state.drawn[1] < 40, 'the nonzero line is drawn')
        assert.deepEqual(state.zeroWidth, [229,227,223,255])
        assert.deepEqual(state.removed, [229,227,223,255])
        assert.equal(state.count, 0)
    } finally { await browser.close(); compiled.dispose() }
})
