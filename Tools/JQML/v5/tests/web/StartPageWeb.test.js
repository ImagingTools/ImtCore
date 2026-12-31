// Run: node --test tests/web
// The page before its application: a sign that it loads while the script is on its way, a link when the script does not come,
// nothing of both once the application is there.
const test = require('node:test')
const assert = require('node:assert/strict')
const path = require('path')
const { playwright, compilePage } = require('./lib')

const SKIP = playwright() ? false : 'no Playwright (npm install playwright, or JQML_PLAYWRIGHT=<path>)'
const ORIGIN = 'https://jqml.test/'

test('a slow script shows that the page loads, a lost one offers another try', { skip: SKIP }, async (t) => {
    let compiled = compilePage({ 'Main.qml': 'import QtQuick\nItem { Text { text: "Ready" } }' })
    let browser = await playwright().chromium.launch()
    t.after(async () => { await browser.close(); compiled.dispose() })
    let page = await browser.newPage()
    let release
    let isLost = true
    await page.route(ORIGIN + 'index.html', route => route.fulfill({ path: path.join(compiled.dir, 'index.html') }))
    await page.route(ORIGIN + 'index.js', async route => {
        await new Promise(resolve => { release = resolve })
        if(isLost) await route.abort('connectionreset')
        else await route.fulfill({ path: path.join(compiled.dir, 'index.js') })
    })

    await page.goto(ORIGIN + 'index.html', { waitUntil: 'commit' })
    await page.locator('#jqml-start i').waitFor({ state: 'visible' })
    assert.equal(await page.locator('#jqml-start p').isVisible(), false)
    release()
    await page.locator('#jqml-start p').waitFor({ state: 'visible' })
    assert.equal(await page.locator('#jqml-start i').isVisible(), false)

    isLost = false
    release = null
    await page.locator('#jqml-start a').click({ noWaitAfter: true })
    await page.locator('#jqml-start i').waitFor({ state: 'visible' })
    while(!release) await page.waitForTimeout(20)
    release()
    await page.waitForFunction(() => window.__root)
    assert.equal(await page.locator('#jqml-start').count(), 0)
})
