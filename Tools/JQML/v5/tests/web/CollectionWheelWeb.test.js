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
        assert.ok(burst>single*4,`rapid notches must advance, got ${burst}`)
        assert.ok(burst<=single*20)
        assert.ok(Math.abs(await scroll(3,1,1)-72)<1,'line-mode mouse notch')
        assert.ok(Math.abs(await scroll(7,0,20)-140)<1,'trackpad follows pixel deltas')
        assert.deepEqual(page.errors,[])
    } finally {await client.close()}
})
