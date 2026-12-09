import QtQuick

// Grid places its children in cells of `columns` columns: a column is as wide as its widest child, a row as tall as its
// tallest; spacing, rowSpacing and columnSpacing are the gaps, padding the room around the cells.
Item {
    width: 400
    height: 300

    Grid {
        id: grid
        columns: 3
        spacing: 4
        Rectangle { id: a; width: 30; height: 20 }
        Rectangle { id: b; width: 50; height: 10 }
        Rectangle { id: c; width: 20; height: 40 }
        Rectangle { id: d; width: 10; height: 25 }
        Rectangle { id: e; width: 60; height: 15 }
    }

    Grid {
        id: spaced
        y: 100
        columns: 2
        spacing: 3
        rowSpacing: 10
        columnSpacing: 7
        padding: 5
        Rectangle { id: s0; width: 20; height: 20 }
        Rectangle { id: s1; width: 30; height: 10 }
        Rectangle { id: s2; width: 25; height: 15 }
    }

    Component.onCompleted: {
        console.log("grid", grid.width, grid.height, grid.implicitWidth, grid.implicitHeight)
        console.log("a", a.x, a.y, "b", b.x, b.y, "c", c.x, c.y)
        console.log("d", d.x, d.y, "e", e.x, e.y)
        console.log("spaced", spaced.width, spaced.height)
        console.log("s0", s0.x, s0.y, "s1", s1.x, s1.y, "s2", s2.x, s2.y)
        console.log("defaults", grid.rows, grid.flow === Grid.LeftToRight, grid.rowSpacing, grid.columnSpacing, spaced.rowSpacing, spaced.columnSpacing, Grid.TopToBottom)
        Qt.quit()
    }
}
