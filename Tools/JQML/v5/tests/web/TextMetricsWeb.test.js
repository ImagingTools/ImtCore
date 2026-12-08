const test = require('node:test')
const assert = require('node:assert/strict')
const { browser, playwright } = require('./lib')

test('text metrics distinguish letter spacing for the same text and font', { skip: !playwright() }, async () => {
    const client = await browser()
    try {
        const page = await client.open(`import QtQuick
Item {
    property alias regularWidth: regular.implicitWidth
    property alias spacedWidth: spaced.implicitWidth
    Text { id: regular; text: "measure me"; font.pixelSize: 20 }
    Text { id: spaced; text: regular.text; font.pixelSize: 20; font.letterSpacing: 4 }
}`)
        const widths = await page.evaluate(() => [window.__root.regularWidth, window.__root.spacedWidth])
        assert.equal(widths[1] - widths[0], 40)
        assert.deepEqual(page.errors, [])
    } finally {
        await client.close()
    }
})
