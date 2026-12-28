const test = require('node:test')
const assert = require('node:assert/strict')
const { browser, playwright } = require('./lib')

// TimeInput: the focus of the field opens a popup with an area behind it that closes the popup by a click elsewhere
test('a popup shown by the focus of a pressed field does not get this press', { skip: !playwright() }, async () => {
    const client = await browser()
    try {
        const page = await client.open(`import QtQuick
Item {
    id: root
    width: 400; height: 300
    property bool opened: false
    property int closed: 0
    TextInput {
        width: 200; height: 30
        onActiveFocusChanged: if(activeFocus) root.opened = true
    }
    Loader {
        anchors.fill: parent
        active: root.opened
        sourceComponent: MouseArea {
            onClicked: { root.opened = false; root.closed++ }
        }
    }
}`)
        await page.mouse.click(100, 15)
        await page.waitForTimeout(50)
        assert.deepEqual(await page.evaluate(() => [window.__root.opened, window.__root.closed]), [true, 0])
        await page.mouse.click(300, 200)
        await page.waitForTimeout(50)
        assert.deepEqual(await page.evaluate(() => [window.__root.opened, window.__root.closed]), [false, 1])
        assert.deepEqual(page.errors, [])
    } finally {
        await client.close()
    }
})
