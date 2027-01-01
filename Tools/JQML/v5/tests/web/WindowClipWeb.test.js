const test = require('node:test')
const assert = require('node:assert/strict')
const { browser, playwright } = require('./lib')

// An item wider than a phone made the browser widen its viewport, and the window of the application with it
test('the window of a phone keeps its width with an item that stands out of it', { skip: !playwright() }, async () => {
    const client = await browser()
    try {
        const page = await client.open(`import QtQuick
Item {
    id: root
    anchors.fill: parent
    property real wide: 100
    Rectangle { width: root.wide; height: 50; color: "red" }
}`, { viewport: { width: 390, height: 660 }, mobile: true })
        await page.evaluate(() => { window.__root.wide = 1080 })
        await page.waitForTimeout(200)
        assert.deepEqual(await page.evaluate(() => [window.innerWidth, window.__root.width]), [390, 390])
        assert.deepEqual(page.errors, [])
    } finally {
        await client.close()
    }
})
