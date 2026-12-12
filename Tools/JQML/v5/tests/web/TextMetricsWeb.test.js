const test = require('node:test')
const assert = require('node:assert/strict')
const { browser, playwright } = require('./lib')

test('text metrics distinguish letter spacing for the same text and font', { skip: !playwright() }, async () => {
    const client = await browser()
    try {
        const page = await client.open(`import QtQuick
Item {
    property alias regularWidth: regular.implicitWidth
    property alias spacedWidth: spaced.implicitWidth
    Text { id: regular; text: "measure me"; font.pixelSize: 20 }
    Text { id: spaced; text: regular.text; font.pixelSize: 20; font.letterSpacing: 4 }
}`)
        const widths = await page.evaluate(() => [window.__root.regularWidth, window.__root.spacedWidth])
        assert.equal(widths[1] - widths[0], 40)
        assert.deepEqual(page.errors, [])
    } finally {
        await client.close()
    }
})

test('elision agrees with the quantized implicit width at fractional pixel boundaries', { skip: !playwright() }, async () => {
    const client = await browser()
    try {
        const page = await client.open(`import QtQuick
Item {
    property alias leftExact: leftExact
    property alias middleExact: middleExact
    property alias rightExact: rightExact
    property alias leftNarrow: leftNarrow
    property alias middleNarrow: middleNarrow
    property alias rightNarrow: rightNarrow
    property alias noneNarrow: noneNarrow
    Text { id: measured; text: "Sign in"; font.family: "Segoe UI"; font.pixelSize: 14 }
    Text { id: leftExact; text: measured.text; width: measured.implicitWidth; font.family: measured.font.family; font.pixelSize: measured.font.pixelSize; elide: Text.ElideLeft }
    Text { id: middleExact; text: measured.text; width: measured.implicitWidth; font.family: measured.font.family; font.pixelSize: measured.font.pixelSize; elide: Text.ElideMiddle }
    Text { id: rightExact; text: measured.text; width: measured.implicitWidth; font.family: measured.font.family; font.pixelSize: measured.font.pixelSize; elide: Text.ElideRight }
    Text { id: leftNarrow; text: measured.text; width: measured.implicitWidth - 1/64; font.family: measured.font.family; font.pixelSize: measured.font.pixelSize; elide: Text.ElideLeft }
    Text { id: middleNarrow; text: measured.text; width: measured.implicitWidth - 1/64; font.family: measured.font.family; font.pixelSize: measured.font.pixelSize; elide: Text.ElideMiddle }
    Text { id: rightNarrow; text: measured.text; width: measured.implicitWidth - 1/64; font.family: measured.font.family; font.pixelSize: measured.font.pixelSize; elide: Text.ElideRight }
    Text { id: noneNarrow; text: measured.text; width: measured.implicitWidth - 1/64; font.family: measured.font.family; font.pixelSize: measured.font.pixelSize; elide: Text.ElideNone }
}`)
        const result = await page.evaluate(() => Object.fromEntries(
            ['leftExact', 'middleExact', 'rightExact', 'leftNarrow', 'middleNarrow', 'rightNarrow', 'noneNarrow']
                .map(name => {
                    const item = window.__root[name]
                    return [name, { line: item.$layout.lines[0], truncated: item.truncated, width: item.width, contentWidth: item.$layout.contentWidth }]
                })
        ))
        for(const name of ['leftExact', 'middleExact', 'rightExact']){
            assert.equal(result[name].line, 'Sign in', name)
            assert.equal(result[name].truncated, false, name)
            assert.ok(result[name].contentWidth <= result[name].width, name)
        }
        for(const name of ['leftNarrow', 'middleNarrow', 'rightNarrow']){
            assert.notEqual(result[name].line, 'Sign in', name)
            assert.equal(result[name].truncated, true, name)
            assert.ok(result[name].contentWidth <= result[name].width, name)
        }
        assert.equal(result.noneNarrow.line, 'Sign in')
        assert.equal(result.noneNarrow.truncated, false)
        assert.ok(result.noneNarrow.contentWidth > result.noneNarrow.width)
        assert.deepEqual(page.errors, [])
    } finally {
        await client.close()
    }
})

test('Text retains one UTF-16 code unit at a positive elide width, as Qt does', { skip: !playwright() }, async () => {
    const client = await browser()
    try {
        const page = await client.open(`import QtQuick
Item {
    property alias left: left
    property alias middle: middle
    property alias right: right
    property alias zero: zero
    property alias multiple: multiple
    Text { id: left; text: "1"; font.pixelSize: 14; font.bold: true; width: 3; elide: Text.ElideLeft }
    Text { id: middle; text: left.text; font: left.font; width: left.width; elide: Text.ElideMiddle }
    Text { id: right; text: left.text; font: left.font; width: left.width; elide: Text.ElideRight }
    Text { id: zero; text: left.text; font: left.font; width: 0; elide: Text.ElideRight }
    Text { id: multiple; text: "12"; font: left.font; width: left.width; elide: Text.ElideRight }
}`)
        const result = await page.evaluate(() => Object.fromEntries(
            ['left', 'middle', 'right', 'zero', 'multiple'].map(name => {
                const item = window.__root[name]
                return [name, { text: item.$text.textContent, truncated: item.truncated, width: item.width, paintedWidth: item.$layout.contentWidth }]
            })
        ))
        for(const name of ['left', 'middle', 'right']){
            assert.equal(result[name].text, '1', name)
            assert.equal(result[name].truncated, true, name)
            assert.ok(result[name].paintedWidth > result[name].width, name)
        }
        for(const name of ['zero', 'multiple']){
            assert.equal(result[name].paintedWidth, 0, name)
            assert.equal(result[name].truncated, true, name)
        }
        assert.deepEqual(page.errors, [])
    } finally {
        await client.close()
    }
})
