// The textarea behind a TextEdit takes input events. It must not show native scrollbars, which a TextEdit of Qt does not
// have: over a rich text view (its logical line breaks), over a plain text a pixel taller than its line, over a text
// wrapped in a box narrower than its words.
const test = require('node:test')
const assert = require('node:assert/strict')
const { browser, playwright } = require('./lib')

const SKIP = playwright() ? false : 'no Playwright (npm install playwright, or JQML_PLAYWRIGHT=<path>)'
let b = null
test.before(async () => { if(!SKIP) b = await browser() })
test.after(async () => { if(b) await b.close() })

const terminalOutput = '[session opened]<br/>Session started (C:/Windows/system32/cmd.exe)<br/>'
    + 'Microsoft Windows [Version 10.0.20348.2966]<br/>(c) Microsoft Corporation. All rights reserved.<br/><br/>'
    + 'C:\\Program Files\\ImagingTools\\AgentinoAgent&gt;mc<br/>'
    + '&#39;mc&#39; is not recognized as an internal or external command,<br/>'
    + 'operable program or batch file.<br/><br/>'
    + 'C:\\Program Files\\ImagingTools\\AgentinoAgent&gt;fdsfds<br/>'
    + '&#39;fdsfds&#39; is not recognized as an internal or external command,<br/>'
    + 'operable program or batch file.<br/><br/>'
    + 'C:\\Program Files\\ImagingTools\\AgentinoAgent&gt;mc<br/>'
    + '&#39;mc&#39; is not recognized as an internal or external command,<br/>'
    + 'operable program or batch file.<br/>'

const page = () => `import QtQuick
Rectangle {
    width: 900; height: 650; color: "black"
    TextEdit {
        id: output
        width: parent.width; height: parent.height
        readOnly: true
        textFormat: TextEdit.RichText
        wrapMode: TextEdit.WrapAnywhere
        font.family: "monospace"; font.pixelSize: 12
        text: ${JSON.stringify(terminalOutput)}
    }
}`

test('rich terminal output does not show the backing textarea scrollbars', { skip: SKIP }, async () => {
    let p = await b.open(page(), { viewport: { width: 920, height: 670 } })
    let state = await p.evaluate(() => {
        let input = document.querySelector('textarea')
        let style = getComputedStyle(input)
        return { scrollWidth: input.scrollWidth, clientWidth: input.clientWidth, overflowX: style.overflowX, overflowY: style.overflowY }
    })
    // The logical lines become separators in the proxy textarea, which does not wrap them like the rich document view.
    assert.ok(state.scrollWidth > state.clientWidth)
    assert.deepEqual([state.overflowX, state.overflowY], ['hidden', 'hidden'])
    assert.deepEqual(p.errors, [])
})

const plainPage = () => `import QtQuick
Rectangle {
    width: 600; height: 400; color: "white"
    Column {
        TextEdit {
            objectName: "title"
            readOnly: true
            width: contentWidth
            font.pixelSize: 22; font.bold: true
            text: "GOLD Card"
        }
        TextEdit {
            objectName: "wrapped"
            readOnly: true
            width: 16
            wrapMode: TextEdit.Wrap
            font.pixelSize: 20
            text: "Name Surname"
        }
    }
}`

test('plain TextEdits do not show the backing textarea scrollbars', { skip: SKIP }, async () => {
    let p = await b.open(plainPage(), { viewport: { width: 620, height: 420 } })
    let state = await p.evaluate(() => [...document.querySelectorAll('textarea')].map(input => {
        let style = getComputedStyle(input)
        return { overflowed: input.scrollWidth > input.clientWidth || input.scrollHeight > input.clientHeight, overflow: [style.overflowX, style.overflowY] }
    }))
    assert.equal(state.length, 2)
    // the narrow wrapped text is taller than its box: a textarea would scroll it
    assert.ok(state[1].overflowed)
    for(let input of state) assert.deepEqual(input.overflow, ['hidden', 'hidden'])
    assert.deepEqual(p.errors, [])
})
