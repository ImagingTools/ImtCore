const test = require('node:test')
const assert = require('node:assert/strict')
const { browser, playwright } = require('./lib')
const skip = playwright() ? false : 'Playwright required'
let b
test.before(async () => { if(!skip) b = await browser() })
test.after(async () => { if(b) await b.close() })
function qml(text, format = 'RichText'){
    return `import QtQuick
Rectangle {
    width: 640; height: 480; color: "white"
    property alias label: label
    property string activated: ""
    property string hovered: ""
    Text { id: label; x:20; y:20; width:400; font.family:"Arial"; font.pixelSize:20
        textFormat: Text.${format}; wrapMode: Text.WordWrap
        text: ${JSON.stringify(text)}
        onLinkActivated: (link) => parent.activated = link
        onLinkHovered: (link) => parent.hovered = link
    }
}`
}
test('Text RichText paints document blocks, CSS, lists and links using measured layout', { skip }, async () => {
    let p = await b.open(qml('<h1>Heading</h1><p><b>Bold</b> <span style="color:red">red</span> <a href="item:42">open</a></p><ul><li>one</li><li>two</li></ul>'))
    let state = await p.evaluate(() => {
        let t = window.__root.label, d = t.$layout.document.layout
        let spans = [...t.$text.querySelectorAll('span')]
        let red = spans.find(s => s.textContent === 'red')
        return { count:d.blocks.length, contentHeight:t.contentHeight, layoutHeight:Math.ceil(d.height), red:getComputedStyle(red).color }
    })
    assert.equal(state.count, 4)
    assert.equal(state.contentHeight, state.layoutHeight)
    assert.equal(state.red, 'rgb(255, 0, 0)')
    assert.ok(await p.evaluate(() => window.__root.label.$layout.document.layout.blocks[2].marker.text === '\u2022'))
    let link = p.locator('[data-href="item:42"]')
    await link.hover()
    assert.equal(await p.evaluate(() => window.__root.hovered), 'item:42')
    let box = await link.boundingBox()
    assert.equal(await p.evaluate(({x,y}) => window.__root.label.linkAt(x-20,y-20), {x:box.x+2,y:box.y+2}), 'item:42')
    await link.click()
    assert.equal(await p.evaluate(() => window.__root.activated), 'item:42')
    await p.mouse.move(600,400)
    assert.equal(await p.evaluate(() => window.__root.label.hoveredLink), '')
    assert.deepEqual(p.errors, [])
    await p.screenshot({path:'/tmp/jqml-v5-richtext.png'})
})
test('StyledText ignores CSS and blocks unsupported by Qt Quick, while keeping inline font and links', { skip }, async () => {
    let p = await b.open(qml('<span style="font-size:60px">normal</span> <b>bold</b><br><a href="item:7">link</a>', 'StyledText'))
    let state = await p.evaluate(() => {
        let t=window.__root.label, spans=[...t.$text.querySelectorAll('span')]
        return {lines:t.lineCount, size:getComputedStyle(spans.find(s=>s.textContent==='normal')).fontSize,weight:getComputedStyle(spans.find(s=>s.textContent==='bold')).fontWeight}
    })
    assert.deepEqual(state,{lines:2,size:'20px',weight:'700'})
    await p.locator('[data-href="item:7"]').click()
    assert.equal(await p.evaluate(()=>window.__root.activated),'item:7')
    assert.deepEqual(p.errors,[])
})
test('StyledText ElideRight clips formatted runs and places an ellipsis inside the width', { skip }, async () => {
    let p=await b.open(`import QtQuick
Item { Text { id: label; width:60; textFormat:Text.StyledText; elide:Text.ElideRight; text:"<b>one two three four</b>" } }`)
    let state=await p.evaluate(()=>{
        let t=window.__root.children[0], spans=[...t.$text.querySelectorAll('span')]
        return { truncated:t.truncated, width:t.contentWidth, text:spans.map(s=>s.textContent).join(''), ellipsis:spans.some(s=>s.textContent==='…'), bold:spans[0]?.style.fontWeight }
    })
    assert.deepEqual(state,{truncated:true,width:60,text:'one two…',ellipsis:true,bold:'700'})
    assert.deepEqual(p.errors,[])
})
test('RichText images and tables render; changing to plain and back discards the old document', { skip }, async () => {
    let source = '<table border="1"><tr><td>A</td><td>B</td></tr></table><p><img width="32" height="24" src="data:image/svg+xml,%3Csvg%20xmlns=%27http://www.w3.org/2000/svg%27%20width=%2732%27%20height=%2724%27%3E%3Crect%20width=%2732%27%20height=%2724%27%20fill=%27red%27/%3E%3C/svg%3E"></p>'
    let p=await b.open(qml(source))
    await p.waitForFunction(()=>window.__root.label.$text.querySelector('img')?.naturalWidth===32)
    assert.ok(await p.evaluate(()=>window.__root.label.$layout.document.layout.tables.length>0))
    await p.evaluate(()=>{let t=window.__root.label;t.textFormat=0;t.text='<b>plain</b>';t.forceLayout()})
    await p.waitForFunction(()=>window.__root.label.$text.textContent==='<b>plain</b>')
    assert.equal(await p.evaluate(()=>window.__root.label.$richDocument),null)
    await p.evaluate(()=>{let t=window.__root.label;t.textFormat=1;t.text='<p>new</p>';t.forceLayout()})
    await p.waitForFunction(()=>window.__root.label.$text.textContent==='new')
    assert.deepEqual(p.errors,[])
})

test('StyledText images use their intrinsic dimensions and survive asynchronous layout updates', { skip }, async () => {
    let p=await b.open(qml('<b>before</b><img src="data:image/svg+xml,%3Csvg%20xmlns=%27http://www.w3.org/2000/svg%27%20width=%2732%27%20height=%2724%27/%3E">after','StyledText'))
    await p.waitForFunction(()=>window.__root.label.$text.querySelector('img')?.style.width==='32px')
    let image=await p.locator('.jq2-text-inner img').boundingBox()
    assert.equal(image.width,32)
    assert.equal(image.height,24)
    assert.deepEqual(p.errors,[])
})
