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
    Text { id: left; text: "1"; font.pixelSize: 14; font.bold: true; width: implicitWidth / 2; elide: Text.ElideLeft }
    Text { id: middle; text: left.text; font: left.font; width: left.width; elide: Text.ElideMiddle }
    Text { id: right; text: left.text; font: left.font; width: left.width; elide: Text.ElideRight }
    Text { id: zero; text: left.text; font: left.font; width: 0; elide: Text.ElideRight }
    Text { id: multiple; text: "12"; font: left.font; width: left.width; elide: Text.ElideRight }
}`)
        const result = await page.evaluate(() => Object.fromEntries(
            ['left', 'middle', 'right', 'zero', 'multiple'].map(name => {
                const item = window.__root[name]
                return [name, { line: item.$layout.lines[0], truncated: item.truncated, width: item.width, paintedWidth: item.$layout.contentWidth, rendered: item.$text.textContent }]
            })
        ))
        for(const name of ['left', 'middle', 'right']){
            assert.equal(result[name].line, '1', name)
            assert.equal(result[name].rendered, '1', name)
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

test('Text measures spacing and wraps at the same precision as implicitWidth', { skip: !playwright() }, async () => {
    const client = await browser()
    try {
        const page = await client.open(`import QtQuick
Item {
    property alias normal: normal
    property alias spaced: spaced
    property alias exact: exact
    property alias helper: helper
    property alias label: label
    Text { id: normal; text: "one two three"; font.pixelSize: 14 }
    Text { id: spaced; text: normal.text; font.pixelSize: 14; font.wordSpacing: 5 }
    Text { id: exact; text: "Sign in"; font.pixelSize: 14; width: implicitWidth; wrapMode: Text.WrapAnywhere }
    Text { id: label; text: "12"; font.pixelSize: 14; font.bold: true; width: helper.width; elide: Text.ElideRight }
    Text { id: helper; visible: false; text: label.text; font: label.font }
}`)
        const state = await page.evaluate(() => {
            const { normal, spaced, exact, label, helper } = window.__root
            return [spaced.implicitWidth - normal.implicitWidth, exact.lineCount, label.truncated, label.$text.textContent, helper.width === label.implicitWidth]
        })
        assert.deepEqual(state, [10, 1, false, '12', true])
        // The current page changes weight without recreating the decorator.
        const pages = await page.evaluate(async () => {
            const { label, helper } = window.__root
            const results = []
            for(const number of ['1', '10', '100']){
                label.text = number
                for(const bold of [false, true]){
                    label.font.bold = bold
                    await new Promise(resolve => requestAnimationFrame(() => requestAnimationFrame(resolve)))
                    results.push([label.$text.textContent, label.truncated, label.implicitWidth === helper.width, helper.font.bold])
                }
            }
            return results
        })
        assert.deepEqual(pages, ['1', '10', '100'].flatMap(n => [[n, false, true, false], [n, false, true, true]]))
        assert.deepEqual(page.errors, [])
    } finally {
        await client.close()
    }
})

test('Text preserves grapheme boundaries, explicit lines and zero-width elision', { skip: !playwright() }, async () => {
    const client = await browser()
    try {
        const page = await client.open(`import QtQuick
Item {
    property alias sample: sample
    property alias wrapped: wrapped
    property alias multi: multi
    property alias zero: zero
    property alias styled: styled
    property alias limited: limited
    property alias formatted: formatted
    Text { id: formatted; text: "<b>A\\u0301B</b>"; textFormat: Text.StyledText; width: 1; wrapMode: Text.WrapAnywhere }
    Text { id: sample; font.pixelSize: 16; elide: Text.ElideRight }
    Text { id: wrapped; text: "A\\u0301B"; width: 1; wrapMode: Text.Wrap }
    Text { id: multi; text: "12345\\n12345"; width: 2; elide: Text.ElideRight }
    Text { id: zero; text: "1"; width: 0; elide: Text.ElideRight }
    Text { id: styled; text: "<b>1</b>"; textFormat: Text.StyledText; width: 1; elide: Text.ElideRight }
    Text { id: limited; text: "X\\nY"; width: 100; maximumLineCount: 1; elide: Text.ElideRight }
}`)
        const result = await page.evaluate(() => {
            const { sample, wrapped, multi, zero, styled, limited, formatted } = window.__root
            let broken = false
            for(const cluster of ['😀', 'A\u0301', '👩‍💻']){
                sample.text = cluster.repeat(5)
                for(let mode of [0, 1, 2]){
                    sample.elide = mode
                    for(let width = 1; width < 80; width++){
                        sample.width = width
                        sample.forceLayout()
                        if(sample.$layout.lines[0].split(cluster).join('').replace('…', '')) broken = true
                    }
                }
            }
            return [wrapped.$layout.lines, multi.truncated, multi.$text.textContent, zero.lineCount,
                styled.$text.textContent, styled.truncated, limited.$text.textContent, broken, formatted.lineCount]
        })
        assert.deepEqual(result, [['A\u0301', 'B'], false, '12345\n12345', 0, '1', true, 'X…', false, 2])
        assert.deepEqual(page.errors, [])
    } finally {
        await client.close()
    }
})
