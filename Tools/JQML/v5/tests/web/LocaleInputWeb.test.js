const test = require('node:test')
const assert = require('node:assert/strict')
const { browser, playwright } = require('./lib')

for(const locale of ['de-DE', 'ru-RU']){
    test('LAB text assignments use the browser locale ' + locale, { skip: !playwright() }, async () => {
        const client = await browser()
        try {
            const page = await client.open(`import QtQuick
TextInput {
    id: root
    width: 300; height: 40
    property double value: 0
    validator: DoubleValidator { bottom: -128; top: 127; decimals: 2 }
    onTextChanged: {
        let decimal = Qt.locale().decimalPoint
        let normalized = root.text.replace(".", decimal)
        if (root.text !== normalized){
            root.text = normalized
            return
        }
        if (root.acceptableInput) root.value = Number(root.text.replace(decimal, "."))
    }
}`, { locale })
            for(const [text, value] of [['92.83', 92.83], ['3.01', 3.01], ['-10.04', -10.04]]){
                const state = await page.evaluate(text => {
                    window.__root.text = text
                    return [window.__root.text, window.__root.value, window.__root.acceptableInput]
                }, text)
                assert.deepEqual(state, [text.replace('.', ','), value, true])
            }
            assert.deepEqual(page.errors, [])
        } finally {
            await client.close()
        }
    })
}
