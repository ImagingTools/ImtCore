'use strict'

const test = require('node:test')
const assert = require('node:assert/strict')
const { playwright, browser } = require('./lib')

// The scene fills the window. A phone must not pull the whole page along when a list inside it has reached its end.
test('the page itself neither scrolls nor bounces', { skip: !playwright() }, async () => {
    const client = await browser()
    try {
        const page = await client.open(`import QtQuick
Rectangle { width: 400; height: 300 }`, { mobile: true })
        assert.deepEqual(await page.evaluate(() => [document.documentElement, document.body].map(node => {
            const style = getComputedStyle(node)
            return [style.overflowY, style.overscrollBehaviorY]
        })), [['hidden', 'none'], ['hidden', 'none']])
        assert.deepEqual(page.errors, [])
    } finally {
        await client.close()
    }
})
