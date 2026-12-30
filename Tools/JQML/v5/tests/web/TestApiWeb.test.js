// window.qmlTest of v5 in a browser: the contract it shares with v4 (../testApiContract.js), what is its own, and
// Tests/GuiTestKit on top of it
const test = require('node:test')
const assert = require('node:assert/strict')
const path = require('node:path')
const { browser, playwright } = require('./lib')
const contract = require('../testApiContract')

const SKIP = playwright() ? false : 'Playwright required'
const KIT = path.resolve(__dirname, '../../../../../Tests/GuiTestKit/lib')

async function withPage(qml, options, fn){
    const client = await browser()
    try {
        const page = await client.open(qml, options)
        await fn(page)
        assert.deepEqual(page.errors, [])
    } finally {
        await client.close()
    }
}

test('v5 keeps the contract of window.qmlTest', { skip: SKIP }, () => withPage(contract.DOCUMENT, {}, async (page) => {
    await page.waitForFunction(() => window.qmlTest.started)
    const failed = await page.evaluate(`(${contract.run})(window.qmlTest, () => window.qmlTest.whenIdle({ timeout: 3000 }))`)
    assert.deepEqual(failed, [])
}))

const COMPONENTS = {
    'MyButton.qml': `import QtQuick
Rectangle { id: button; width: 90; height: 30; signal clicked(); MouseArea { anchors.fill: parent; onClicked: button.clicked() } }`,
    'MyField.qml': `import QtQuick
Rectangle { property alias text: input.text; property int edits: 0; id: field; width: 200; height: 30
    TextInput { id: input; anchors.fill: parent; onTextEdited: field.edits++ } }`,
}

const APPLICATION = `import QtQuick
import QtQuick.Controls
Item {
    id: root
    objectName: "root"
    anchors.fill: parent
    property string log: ""
    property var point: ({ a: [1, { b: 2 }] })
    property size area: Qt.size(3, 4)
    MyButton { objectName: "SaveButton"; x: 10; y: 10; property int extra: 1; onClicked: root.log += "save;" }
    MyButton { objectName: "OpenButton"; x: 120; y: 10; onClicked: popup.open() }
    MyButton { objectName: "HiddenButton"; x: 230; y: 10; visible: false }
    MyField { objectName: "LoginInput"; x: 10; y: 60; text: "old" }
    TextInput { objectName: "Upper"; x: 230; y: 60; width: 100; height: 30; onTextEdited: text = text.toUpperCase() }
    TextInput { objectName: "Masked"; x: 340; y: 60; width: 100; height: 30; inputMask: "99-99" }
    TextInput { objectName: "Short"; x: 450; y: 60; width: 100; height: 30; maximumLength: 3 }
    TextInput { objectName: "Fixed"; x: 560; y: 60; width: 100; height: 30; readOnly: true; text: "fixed" }
    Rectangle { objectName: "FixedField"; x: 670; y: 60; width: 100; height: 30; TextInput { anchors.fill: parent; readOnly: true; text: "fixed" } }
    MyField { objectName: "Notes"; x: 10; y: 400; TextEdit { objectName: "NotesText"; anchors.fill: parent } }
    MouseArea { objectName: "Right"; x: 10; y: 450; width: 50; height: 30; acceptedButtons: Qt.LeftButton | Qt.RightButton
        onClicked: (mouse) => root.log += mouse.button === Qt.RightButton ? "right;" : "left;"
        onDoubleClicked: root.log += "double;" }
    Rectangle { objectName: "Turned"; x: 300; y: 300; width: 40; height: 20; rotation: 90 }
    Rectangle { objectName: "Animated"; x: 400; y: 300; width: 10; height: 10
        NumberAnimation on x { id: move; running: false; from: 400; to: 500; duration: 400 }
        function go(){ move.start(); return { ok: true } } }
    Popup { id: popup; x: 300; y: 150; width: 200; height: 100; modal: true
        contentItem: Item { objectName: "Dialog"; MyButton { objectName: "OkButton"; onClicked: { root.log += "ok;"; popup.close() } } } }
    ListView { objectName: "Table"; x: 10; y: 100; width: 200; height: 200; clip: true; model: 1000
        delegate: Rectangle { objectName: "TableRow_" + index; width: 200; height: 20; Text { objectName: "name"; text: "row " + index } } }
}`

test('names of components, values, popups, editors and animations', { skip: SKIP }, () => withPage(APPLICATION, { files: COMPONENTS }, async (page) => {
    const result = await page.evaluate(async () => {
        const t = window.qmlTest, one = (selector) => t.find(null, selector)[0].id, out = {}
        const log = () => { const id = one('root'), text = t.get(id, 'log'); t.set(id, 'log', ''); return text }
        out.types = ['root', 'SaveButton', 'SaveButton > *', 'LoginInput > *'].map((selector) => { const { type, qmlType } = t.find(null, selector)[0]; return type + ' ' + qmlType })
        out.byComponent = t.count(null, '@MyButton')
        out.byType = t.count(null, '@MyButton') + t.count(null, '@MyField') < t.count(null, '@Rectangle')
        out.values = [t.get(one('root'), 'point'), t.get(one('root'), 'area'), t.get(one('SaveButton'), 'parent').objectName, t.get(one('SaveButton'), 'border').width]
        out.turned = (({ x, y, width, height }) => [x, y, width, height].map(Math.round))(t.info(one('Turned')).box)
        // the rows a view keeps outside of it are not in the page, and their boxes say so
        const rows = t.find(null, '"TableRow_*"').map((row) => t.info(row.id).box)
        out.rows = rows.length > 10 && rows.every((box, index) => box.height === 20 && Math.round(box.y) === 100 + index * 20)

        await t.click(one('OpenButton'))
        await t.whenIdle()
        out.modal = t.actionability(one('SaveButton')).reasons
        await t.click(one('OkButton'))
        await t.whenIdle()
        out.popup = log()

        await t.fill(one('Upper'), 'abc')
        await t.fill(one('Masked'), '1234')
        await t.fill(one('Short'), 'abcdef')
        await t.fill(one('Fixed'), 'x')
        await t.fill(one('NotesText'), 'a\nb')
        await t.whenIdle()
        out.texts = ['Upper', 'Masked', 'Short', 'Fixed', 'NotesText'].map((name) => t.get(one(name), 'text'))

        await t.click(one('Right'), { button: 'right' })
        await t.click(one('Right'), { clickCount: 2 })
        out.buttons = log()

        await t.wheel(one('Table'), 0, 240)
        await t.whenIdle()
        out.wheel = t.get(one('Table'), 'contentY') > 0

        out.called = t.call(one('Animated'), 'go')
        out.busy = [t.busy(), await t.whenIdle({ timeout: 100 }), await t.whenIdle({ timeout: 5000 }), t.get(one('Animated'), 'x')]
        return out
    })
    assert.deepEqual(result, {
        types: ['Item Main', 'Rectangle MyButton', 'MouseArea MouseArea', 'TextInput TextInput'],
        byComponent: 3,
        byType: true,
        values: [{ a: [1, { b: 2 }] }, { width: 3, height: 4 }, 'root', 1],
        turned: [310, 290, 20, 40],
        rows: true,
        modal: ['is covered by Overlay \'overlay\''],
        popup: 'ok;',
        texts: ['ABC', '12-34', 'abc', 'fixed', 'a\nb'],
        buttons: 'right;left;double;',
        wheel: true,
        called: { ok: true },
        busy: [true, false, true, 500],
    })
}))

test('whenIdle waits for the requests of the application', { skip: SKIP }, () => withPage(`import QtQuick
Item { objectName: "root"; property string answer: ""
    function ask(async) { let request = new XMLHttpRequest(); request.onreadystatechange = () => { if(request.readyState === 4) answer = request.responseText }
        request.open("GET", "https://jqml.test/data", async); request.send(); return request }
    function abort() { ask(true).abort() } }`, { secureOrigin: true }, async (page) => {
    await page.route('https://jqml.test/data', async (route) => {
        await new Promise((resolve) => setTimeout(resolve, 400))
        await route.fulfill({ status: 200, body: 'done' })
    })
    const result = await page.evaluate(async () => {
        const t = window.qmlTest, id = t.find(null, 'root')[0].id, idle = (timeout) => t.whenIdle({ timeout }), out = []
        t.call(id, 'ask', [true])
        out.push(await idle(150), t.get(id, 'answer'), await idle(5000), t.get(id, 'answer'))
        t.call(id, 'abort')
        out.push(await idle(300))
        t.call(id, 'ask', [false])
        out.push(await idle(300))
        return out
    })
    assert.deepEqual(result, [false, '', true, 'done', true, true])
}))

test('Tests/GuiTestKit drives an application of v5', { skip: SKIP }, () => withPage(APPLICATION, { files: COMPONENTS }, async (page) => {
    const dom = require(path.join(KIT, 'dom')), actions = require(path.join(KIT, 'actions')), { waitForStable } = require(path.join(KIT, 'stability'))
    const log = () => page.evaluate(() => window.__root.log)
    await waitForStable(page)
    assert.equal(await dom.isQml(page), true)
    await actions.click(page, ['SaveButton'])
    assert.equal(await log(), 'save;')
    assert.equal(await dom.countVisible(page, ['HiddenButton']), 0)
    assert.equal(await dom.countAny(page, ['HiddenButton']), 1)
    await assert.rejects(actions.click(page, ['HiddenButton'], { timeout: 200 }), /present but not visible/)

    await actions.click(page, ['OpenButton'])
    await actions.click(page, ['Dialog', 'OkButton'])
    assert.equal(await log(), 'save;ok;')

    await actions.fill(page, ['LoginInput'], 'пользователь 1')
    assert.equal(await actions.textInputValue(page, ['LoginInput']), 'пользователь 1')
    // the old text removed at once, then a key per character
    assert.equal(await page.evaluate(() => window.qmlTest.get(window.qmlTest.find(null, 'LoginInput')[0].id, 'edits')), 15)
    await actions.fill(page, ['LoginInput'], '!', { clear: false })
    assert.equal(await actions.textInputValue(page, ['LoginInput']), 'пользователь 1!')
    await dom.locate(page, '[objectName="LoginInput"] input').first().fill('')
    assert.equal(await actions.textInputValue(page, ['LoginInput']), '')
    await actions.fill(page, ['Notes'], 'заметка')
    assert.equal(await actions.textInputValue(page, ['Notes']), 'заметка')
    await assert.rejects(actions.fill(page, ['FixedField'], 'new'), /did not take effect/)

    const rows = dom.locate(page, '[objectName^="TableRow_"][visible]')
    assert.deepEqual((await rows.run('cellTexts', { cell: 'name' })).slice(0, 2), ['row 0', 'row 1'])
    const [mask] = await dom.columnRects(page, ['name'])
    assert.deepEqual([mask.x, mask.y, mask.height], [10, 100, 200])
}))
