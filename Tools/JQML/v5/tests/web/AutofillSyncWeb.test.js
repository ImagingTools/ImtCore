const test = require('node:test')
const assert = require('node:assert/strict')
const { browser, playwright } = require('./lib')

test('a saved DOM value is synchronized before focus repaint and hides the QML placeholder', { skip: !playwright() }, async () => {
    const client = await browser()
    try {
        const page = await client.open(`import QtQuick
Item {
    width: 400; height: 200
    property alias field: field
    property alias hint: hint
    TextInput { id: field; width: 300; height: 40 }
    Text { id: hint; text: "Username"; visible: field.text === "" }
}`)
        const state = await page.evaluate(() => {
            const field = window.__root.field
            field.$input.value = 'saved user'
            field.$input.focus()
            return [field.text, field.$input.value, window.__root.hint.visible]
        })
        assert.deepEqual(state, ['saved user', 'saved user', false])
        const scripted = await page.evaluate(() => {
            const field = window.__root.field
            field.$input.blur()
            JQ.batch(() => {
                field.text = 'written in QML'
                field.$input.focus()
            })
            return [field.text, field.$input.value]
        })
        assert.deepEqual(scripted, ['written in QML', 'written in QML'])
        assert.deepEqual(page.errors, [])
    } finally {
        await client.close()
    }
})

test('the autofill animation synchronizes text before an unrelated repaint can erase it', { skip: !playwright() }, async () => {
    const client = await browser()
    try {
        const page = await client.open(`import QtQuick
TextInput { width: 300; height: 40; echoMode: TextInput.Password }`, { secureOrigin: true })
        const state = await page.evaluate(() => {
            const field = window.__root
            field.$input.value = 'saved password'
            field.$input.dispatchEvent(new AnimationEvent('animationstart', { animationName: 'jq2-autofilled' }))
            field.echoMode = 0
            return [field.text, field.$input.value]
        })
        assert.deepEqual(state, ['saved password', 'saved password'])
        assert.deepEqual(page.errors, [])
    } finally {
        await client.close()
    }
})
