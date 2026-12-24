const test = require('node:test')
const assert = require('node:assert/strict')
const { browser, playwright } = require('./lib')

// TicketEditor: a button shows the title field and gives it the focus, the field is hidden again after the edit
test('a field gets the keyboard when it is shown and focused at once, each time', { skip: !playwright() }, async () => {
    const client = await browser()
    try {
        const page = await client.open(`import QtQuick
Item {
    id: root
    width: 400; height: 300
    property bool editing: false
    property alias field: field
    function edit(){
        editing = true
        field.forceActiveFocus()
    }
    Row {
        visible: root.editing
        FocusScope {
            width: 200; height: 30
            TextInput { id: field; anchors.fill: parent; focus: true }
        }
    }
}`)
        for(const text of ['a', 'b', 'c']){
            await page.evaluate(() => window.__root.edit())
            await page.waitForTimeout(50)
            await page.keyboard.type(text)
            await page.evaluate(() => { window.__root.editing = false })
            await page.waitForTimeout(50)
        }
        assert.equal(await page.evaluate(() => window.__root.field.text), 'abc')
        assert.deepEqual(page.errors, [])
    } finally {
        await client.close()
    }
})

// TicketEditor: the comment field had the focus when the edit of a message is opened
test('a shown field takes the keyboard from the field that had it', { skip: !playwright() }, async () => {
    const client = await browser()
    try {
        const page = await client.open(`import QtQuick
Item {
    id: root
    width: 400; height: 300
    property bool editing: false
    property alias field: field
    property alias other: other
    TextInput { id: other; width: 200; height: 30; focus: true }
    Row {
        y: 50
        visible: root.editing
        TextEdit {
            id: field
            width: 200; height: 30
            onVisibleChanged: if(visible) forceActiveFocus()
        }
    }
}`)
        await page.evaluate(() => window.__root.other.forceActiveFocus())
        await page.keyboard.type('x')
        await page.evaluate(() => { window.__root.editing = true })
        await page.waitForTimeout(50)
        await page.keyboard.type('abc')
        assert.equal(await page.evaluate(() => window.__root.field.text), 'abc')
        assert.equal(await page.evaluate(() => window.__root.other.text), 'x')
        assert.deepEqual(page.errors, [])
    } finally {
        await client.close()
    }
})
