const test = require('node:test')
const assert = require('node:assert/strict')
const { browser, playwright } = require('./lib')

// a dialog over a page: the native control of a field of the page lies under the point of the press as well
test('a press on an item gives no focus to the text field behind it', { skip: !playwright() }, async () => {
    const client = await browser()
    try {
        const page = await client.open(`import QtQuick
Item {
    id: root
    width: 400; height: 300
    property int clicks: 0
    property bool focused: field.activeFocus
    TextInput { id: field; width: 200; height: 30; text: "behind" }
    MouseArea {
        id: dialog
        anchors.fill: parent
        onClicked: root.clicks++
    }
    property alias dialogShown: dialog.visible
}`)
        await page.mouse.click(100, 15)
        await page.waitForTimeout(50)
        assert.deepEqual(await page.evaluate(() => [window.__root.clicks, window.__root.focused, document.activeElement.tagName]), [1, false, 'BODY'])
        await page.evaluate(() => { window.__root.dialogShown = false })
        await page.waitForTimeout(50)
        await page.mouse.click(100, 15)
        await page.waitForTimeout(50)
        assert.deepEqual(await page.evaluate(() => [window.__root.clicks, window.__root.focused, document.activeElement.tagName]), [1, true, 'INPUT'])
        assert.deepEqual(page.errors, [])
    } finally {
        await client.close()
    }
})
