import QtQuick
import QtTest
Item {
    width:400; height:300
    ListView {
        id:rows; width:400;height:300;model:1000
        boundsBehavior:Flickable.StopAtBounds
        delegate:Rectangle {width:400;height:32
            property alias cells:cells
            ListView {id:cells;width:400;height:32;orientation:ListView.Horizontal;model:10
                delegate:Rectangle{width:120;height:32;color:index%2?"#eee":"white"}
            }
        }
    }
    TestCase {when:windowShown
        function test_wheel(){
            mouseWheel(rows,100,100,0,-120);wait(800)
            var single = rows.contentY
            console.log("single",Math.round(single))
            rows.contentY=0
            for(var i=0;i<20;i++){mouseWheel(rows,100,100,0,-120);wait(10)}
            wait(800)
            console.log("burst advances", rows.contentY > single * 4, rows.contentY <= single * 20)
            rows.contentY=0
            mouseWheel(rows,100,100,0,-240);wait(800)
            console.log("double",Math.round(rows.contentY))
            mouseWheel(rows,100,100,0,120);wait(800)
            console.log("reverse",Math.round(rows.contentY))
            // A scrollbar changes contentY directly, then the wheel must continue from that position.
            rows.contentY=500
            mouseWheel(rows,100,100,0,-120);wait(800)
            console.log("after scrollbar position",Math.round(rows.contentY))
            rows.contentY=rows.contentHeight-rows.height
            var end=rows.contentY
            mouseWheel(rows,100,100,0,-120);wait(400)
            console.log("at end",Math.round(rows.contentY-end))
            mouseWheel(rows,100,100,0,120);wait(800)
            console.log("leave end",Math.round(end-rows.contentY))
            rows.contentY=0;wait(200)
            var cells=rows.itemAtIndex(0).cells
            mouseWheel(rows,100,10,-120,0);wait(800)
            console.log("horizontal cells",Math.round(cells.contentX),Math.round(rows.contentY))
        }
    }
}
