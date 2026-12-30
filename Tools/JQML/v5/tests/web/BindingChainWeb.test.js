const test = require('node:test')
const assert = require('node:assert/strict')
const { browser, playwright } = require('./lib')

test('a cold chain of 2000 property bindings propagates every change synchronously', { skip: !playwright() }, async () => {
    const client = await browser()
    try {
        const properties = Array.from({ length: 2000 }, (_, i) =>
            'property int p' + i + ': ' + (i ? 'p' + (i - 1) : 'v') + ' + 1')
        const page = await client.open('import QtQuick\nItem { property int v: 0\n' + properties.join('\n') + '\n}')
        const failures = await page.evaluate(() => {
            const root = window.__root
            let failures = 0
            for(let i = 1; i <= 100; i++){
                root.v = i
                if(root.p1999 !== i + 2000) failures++
            }
            return failures
        })
        assert.equal(failures, 0)
        assert.deepEqual(page.errors, [])
    } finally {
        await client.close()
    }
})
