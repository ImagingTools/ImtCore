import QtQuick

// `rows` alone gives as many columns as the children need; `flow: Grid.TopToBottom` fills a column before the next one.
// Without columns and rows a Grid has 4 columns.
Item {
    width: 400
    height: 300

    Grid {
        id: byRows
        rows: 2
        spacing: 2
        Rectangle { id: r0; width: 10; height: 10 }
        Rectangle { id: r1; width: 20; height: 15 }
        Rectangle { id: r2; width: 30; height: 5 }
        Rectangle { id: r3; width: 15; height: 25 }
        Rectangle { id: r4; width: 5; height: 5 }
    }

    Grid {
        id: down
        y: 100
        rows: 2
        flow: Grid.TopToBottom
        Rectangle { id: t0; width: 10; height: 10 }
        Rectangle { id: t1; width: 20; height: 15 }
        Rectangle { id: t2; width: 30; height: 5 }
        Rectangle { id: t3; width: 15; height: 25 }
    }

    Grid {
        id: plain
        y: 200
        Repeater {
            model: 6
            Rectangle { width: 10 + index; height: 10 }
        }
    }

    Component.onCompleted: {
        console.log("byRows", byRows.width, byRows.height, byRows.columns)
        console.log("r", r0.x, r0.y, r1.x, r1.y, r2.x, r2.y, r3.x, r3.y, r4.x, r4.y)
        console.log("down", down.width, down.height, down.flow === Grid.TopToBottom)
        console.log("t", t0.x, t0.y, t1.x, t1.y, t2.x, t2.y, t3.x, t3.y)
        console.log("plain", plain.width, plain.height, plain.columns, plain.rows)
        for (var i = 0; i < 6; i++)
            console.log("plain child", i, plain.children[i].x, plain.children[i].y)
        Qt.quit()
    }
}
