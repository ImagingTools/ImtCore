const test = require('node:test')
const assert = require('node:assert/strict')
const { browser, playwright } = require('./lib')

test('shared controls keep QML colors and values when autofilled and when password visibility changes', { skip: !playwright() }, async () => {
    const client = await browser()
    try {
        const page = await client.open(`import QtQuick
Rectangle {
    width:500; height:300; color:"#203040"
    property alias field:field
    property alias password:password
    property alias secret:secret
    TextInput {id:field; width:300; height:40; color:"#abcdef"; text:"Autofilled value"}
    TextInput {id:password; y:50; width:300; height:40; echoMode:TextInput.Password; color:"white"}
    TextInput {id:secret; y:100; width:300; height:40; echoMode:TextInput.NoEcho; color:"white"}
}`)
        const attrs = await page.evaluate(() => [window.__root.field.$input.autocomplete,window.__root.password.$input.autocomplete])
        assert.deepEqual(attrs,['off','current-password'])
        await page.evaluate(() => {
            let p=window.__root.password
            p.$input.value='saved password'
            p.$input.dispatchEvent(new Event('change',{bubbles:true}))
            p.echoMode=0
        })
        assert.deepEqual(await page.evaluate(()=>[window.__root.password.text,window.__root.password.$input.type,window.__root.password.$input.autocomplete]),['saved password','text','current-password'])
        await page.evaluate(()=>window.__root.password.echoMode=2)
        assert.equal(await page.evaluate(()=>window.__root.password.$input.type),'password')
        const session=await page.context().newCDPSession(page)
        await session.send('DOM.enable')
        await session.send('CSS.enable')
        const doc=await session.send('DOM.getDocument')
        const nodes=await session.send('DOM.querySelectorAll',{nodeId:doc.root.nodeId,selector:'.jq2-input'})
        for(const nodeId of nodes.nodeIds) await session.send('CSS.forcePseudoState',{nodeId,forcedPseudoClasses:['autofill']})
        const colors=await page.evaluate(()=>[window.__root.field,window.__root.secret].map(t=>{
            const s=getComputedStyle(t.$input)
            return [s.webkitTextFillColor,s.backgroundClip]
        }))
        assert.deepEqual(colors,[['rgb(171, 205, 239)','text'],['rgba(0, 0, 0, 0)','text']])
        await page.screenshot({path:'/tmp/jqml-v5-autofill.png'})
        assert.deepEqual(page.errors,[])
    } finally { await client.close() }
})
