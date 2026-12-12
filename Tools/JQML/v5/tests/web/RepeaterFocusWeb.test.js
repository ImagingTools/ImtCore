const test = require('node:test')
const assert = require('node:assert/strict')
const { browser, playwright } = require('./lib')

for(const fallback of [false, true]){
    test('Repeater keeps keyboard focus when placing a new page' + (fallback ? ' without moveBefore' : ''), { skip: !playwright() }, async () => {
        const client = await browser()
        try {
            const page = await client.open(`import QtQuick
Item {
    width: 400; height: 300
    property alias pages: pages
    Repeater {
        id: pages
        model: 0
        delegate: Item {
            width: 400; height: 300
            property alias username: username
            property alias password: password
            TextInput { id: username; width: 200; height: 30 }
            TextInput { id: password; y: 40; width: 200; height: 30; echoMode: TextInput.Password }
            Component.onCompleted: username.forceActiveFocus()
        }
    }
    Item { width: 1; height: 1 }
}`)
            const focus = await page.evaluate(fallback => {
                const pages = window.__root.pages
                if(fallback) pages.$dom.parentNode.moveBefore = undefined
                pages.model = 1
                const field = pages.itemAt(0).username
                return [field.activeFocus, document.activeElement === field.$input]
            }, fallback)
            assert.deepEqual(focus, [true, true])
            await page.keyboard.type('first')
            assert.equal(await page.evaluate(() => window.__root.pages.itemAt(0).username.text), 'first')
            await page.evaluate(() => window.__root.pages.itemAt(0).password.forceActiveFocus())
            await page.keyboard.type('second')
            assert.deepEqual(await page.evaluate(() => {
                const item = window.__root.pages.itemAt(0)
                return [item.username.text, item.password.text, document.activeElement === item.password.$input]
            }), ['first', 'second', true])
            assert.deepEqual(page.errors, [])
        } finally {
            await client.close()
        }
    })
}
