const test = require('node:test')
const assert = require('node:assert/strict')
const { browser, playwright } = require('./lib')

test('collection rows scroll continuously for rapid mouse notches and preserve trackpad pixels', {skip:!playwright()}, async()=>{
    const client=await browser()
    try {
        const page=await client.open(`import QtQuick
Item {
    width:400;height:300
    property alias rows:rows
    ListView {id:rows;width:400;height:300;model:1000;boundsBehavior:Flickable.StopAtBounds
        delegate:Rectangle {width:400;height:32
            ListView {width:400;height:32;orientation:ListView.Horizontal;model:10
                delegate:Rectangle {width:120;height:32;color:index%2?"#eee":"white"}
            }
        }
    }
}`)
        const scroll=async(delta,mode,count)=>page.evaluate(async({delta,mode,count})=>{
            window.__root.rows.contentY=0
            for(let i=0;i<count;i++){
                window.dispatchEvent(new WheelEvent('wheel',{clientX:100,clientY:100,deltaY:delta,deltaMode:mode,cancelable:true}))
                if(count>1) await new Promise(resolve=>setTimeout(resolve,10))
            }
            await new Promise(resolve=>setTimeout(resolve,500))
            return window.__root.rows.contentY
        },{delta,mode,count})
        const single=await scroll(100,0,1)
        assert.ok(Math.abs(single-72)<1)
        const burst=await scroll(100,0,20)
        assert.ok(Math.abs(burst-single*20)<1,`lost wheel steps: got ${burst}`)
        assert.ok(Math.abs(await scroll(3,1,5)-360)<1,'line-mode mouse notches')
        assert.ok(Math.abs(await scroll(7,0,20)-140)<1,'trackpad follows pixel deltas')
        assert.deepEqual(page.errors,[])
    } finally {await client.close()}
})

test('table wheel handles a burst in one frame, scrollbar jumps, reversal and pixel input', { skip: !playwright() }, async () => {
    const client = await browser()
    try {
        const page = await client.open(`import QtQuick
TableView {
    width: 400; height: 300; model: 1000
    boundsBehavior: Flickable.StopAtBounds
    delegate: Rectangle { implicitWidth: 400; implicitHeight: 32 }
}`)
        const result = await page.evaluate(async () => {
            const table = window.__root
            const wait = () => new Promise(resolve => setTimeout(resolve, 420))
            const fire = deltaY => window.dispatchEvent(new WheelEvent('wheel', {
                clientX: 100, clientY: 100, deltaY, cancelable: true,
            }))
            const burst = () => { for(let i = 0; i < 10; i++) fire(100) }
            burst()
            await wait()
            const down = table.contentY
            burst()
            table.contentY = 500
            fire(100)
            await wait()
            const jump = table.contentY
            burst()
            fire(-100)
            await wait()
            const reverse = table.contentY
            burst()
            fire(7)
            await wait()
            const pixel = table.contentY
            const end = table.contentHeight - table.height
            table.contentY = end - 20
            burst()
            await wait()
            return { down, jump, reverse, pixel, gap: end - table.contentY, atEnd: fire(100), moving: table.moving }
        })
        assert.equal(result.down, 720)
        assert.equal(result.jump, 572)
        assert.ok(result.reverse >= 500 && result.reverse < 530, JSON.stringify(result))
        assert.ok(result.pixel >= result.reverse + 7 && result.pixel < result.reverse + 30, JSON.stringify(result))
        assert.equal(result.gap, 0)
        assert.equal(result.atEnd, true)
        assert.equal(result.moving, false)
        assert.deepEqual(page.errors, [])
    } finally {
        await client.close()
    }
})
