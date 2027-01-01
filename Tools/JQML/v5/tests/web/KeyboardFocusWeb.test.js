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

// iOS shows the keyboard for a focus() during the touch only, also when the input has the focus already
test('a press focuses the input again when it got the focus without a press', { skip: !playwright() }, async () => {
    const client = await browser()
    try {
        const page = await client.open(`import QtQuick
Item {
    width: 400; height: 300
    property alias field: input
    TextInput {
        id: input
        width: 200; height: 30
        Component.onCompleted: forceActiveFocus()
    }
}`, { mobile: true })
        await page.evaluate(() => {
            const input = window.__root.field.$input
            const focus = input.focus
            window.calls = []
            window.blurs = 0
            input.addEventListener('blur', () => window.blurs++)
            input.focus = function(options){
                window.calls.push([document.activeElement === input, window.event && window.event.type])
                return focus.call(this, options)
            }
        })
        await page.tap('input')
        await page.waitForTimeout(50)
        assert.deepEqual(await page.evaluate(() => window.calls), [[true, 'mousedown']])
        await page.keyboard.type('abc')
        assert.deepEqual(await page.evaluate(() => [window.__root.field.text, window.__root.field.activeFocus, window.blurs]), ['abc', true, 0])
        assert.deepEqual(page.errors, [])
    } finally {
        await client.close()
    }
})

test('only Safari on a phone is kept from zooming into a field', { skip: !playwright() }, async () => {
    const client = await browser()
    const qml = `import QtQuick
TextInput { width: 200; height: 30; font.pixelSize: 14 }`
    const scale = page => page.evaluate(() => document.querySelector('meta[name=viewport]').content)
    try {
        const phone = await client.open(qml, { mobile: true, userAgent: 'Mozilla/5.0 (iPhone; CPU iPhone OS 18_7 like Mac OS X) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/26.1 Mobile/15E148 Safari/604.1' })
        assert.equal(await scale(phone), 'width=device-width, initial-scale=1.0, maximum-scale=1')
        assert.deepEqual(phone.errors, [])
        const other = await client.open(qml, { mobile: true })
        assert.equal(await scale(other), 'width=device-width, initial-scale=1.0')
    } finally {
        await client.close()
    }
})
