const test = require('node:test')
const assert = require('node:assert/strict')
const path = require('path')
const { browser, playwright } = require('./lib')

const CONFIG = JSON.stringify({ dirs: [], typeDirs: [path.resolve(__dirname, '../../../../../Qml/imtqml').replace(/\\/g, '/')] })

// the frame around the focused element is for those who move with the keyboard (as :focus-visible)
test('KeyboardFocus is shown after Tab and hidden after a press of the mouse', { skip: !playwright() }, async () => {
    const client = await browser()
    try {
        const page = await client.open(`import QtQuick
import com.imtcore.imtqml 1.0
Item {
    id: root
    width: 400; height: 300
    property bool shown: KeyboardFocus.isShown
    Item { width: 50; height: 50; activeFocusOnTab: true; focus: true }
    Item { x: 60; width: 50; height: 50; activeFocusOnTab: true }
}`, { files: { 'test.json': CONFIG } })
        const shown = () => page.evaluate(() => window.__root.shown)
        assert.equal(await shown(), false)
        await page.keyboard.press('ArrowDown')
        assert.equal(await shown(), false)
        await page.keyboard.press('Tab')
        assert.equal(await shown(), true)
        await page.mouse.click(300, 200)
        assert.equal(await shown(), false)
        await page.keyboard.press('Shift+Tab')
        assert.equal(await shown(), true)
        assert.deepEqual(page.errors, [])
    } finally {
        await client.close()
    }
})
