const test = require('node:test')
const assert = require('node:assert/strict')
const { browser, playwright } = require('./lib')

const SKIP = playwright() ? false : 'Playwright required'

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
