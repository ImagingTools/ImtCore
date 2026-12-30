const test = require('node:test')
const assert = require('node:assert/strict')
const { browser, playwright } = require('./lib')

const SKIP = playwright() ? false : 'Playwright required'

test('the cursor goes to the end when onTextChanged sets another text', { skip: SKIP }, async () => {
    const client = await browser()
    try {
        const page = await client.open(`import QtQuick
Item {
    property alias field: input
    TextInput {
        id: input
        width: 200; height: 30
        onTextChanged: {
            let pairs = text.replace(/:/g, '').match(/../g)
            if(pairs && text.length % 3 === 2) text = pairs.join(':') + ':'
        }
    }
}`)
        await page.click('input')
        await page.keyboard.type('001122')
        assert.deepEqual(await page.evaluate(() => [window.__root.field.text, window.__root.field.cursorPosition]), ['00:11:22:', 9])
        assert.deepEqual(page.errors, [])
    } finally {
        await client.close()
    }
})

test('TextInput.paste reads the external clipboard when there was no same-turn copy', { skip: SKIP }, async () => {
    const client = await browser()
    try {
        const page = await client.open(`import QtQuick
Item {
    property alias field: input
    TextInput { id: input; text: "hello world" }
}`, { clipboard: true })
        await page.evaluate(async () => {
            await navigator.clipboard.writeText('external')
            window.__root.field.select(6, 11)
            await window.__root.field.paste()
        })
        assert.equal(await page.evaluate(() => window.__root.field.text), 'hello external')
        assert.deepEqual(page.errors, [])
    } finally {
        await client.close()
    }
})
