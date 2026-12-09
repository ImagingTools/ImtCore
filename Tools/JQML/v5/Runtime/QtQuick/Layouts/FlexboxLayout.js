const { GroupObject } = require('../../Core/QtObject')
const { defineType } = require('../../Core/type')
const { Item } = require('../Item')
const { Layout, hints, solve } = require('./Layout')

const E = {
    Column: 0, ColumnReverse: 1, Row: 2, RowReverse: 3,
    NoWrap: 0, Wrap: 1, WrapReverse: 2,
    AlignAuto: 0, AlignStart: 1, AlignCenter: 2, AlignEnd: 3, AlignStretch: 4, AlignBaseline: 5,
    AlignSpaceBetween: 6, AlignSpaceAround: 7, AlignSpaceEvenly: 8,
    JustifyStart: 0, JustifyCenter: 1, JustifyEnd: 2, JustifySpaceBetween: 3, JustifySpaceAround: 4, JustifySpaceEvenly: 5,
}

function distribute(mode, free, count){
    switch(mode){
        case E.JustifyCenter: return [free / 2, 0]
        case E.JustifyEnd: return [free, 0]
        case E.JustifySpaceBetween: return [0, count > 1 ? Math.max(free, 0) / (count - 1) : 0]
        case E.JustifySpaceAround: {
            const gap = Math.max(free, 0) / count
            return [free < 0 ? free / 2 : gap / 2, gap]
        }
        case E.JustifySpaceEvenly: {
            const gap = Math.max(free, 0) / (count + 1)
            return [free < 0 ? free / 2 : gap, gap]
        }
        default: return [0, 0]
    }
}
const CONTENT_MODE = {
    [E.AlignCenter]: E.JustifyCenter, [E.AlignEnd]: E.JustifyEnd, [E.AlignSpaceBetween]: E.JustifySpaceBetween,
    [E.AlignSpaceAround]: E.JustifySpaceAround, [E.AlignSpaceEvenly]: E.JustifySpaceEvenly,
}

class FlexboxAttached extends GroupObject {}
defineType(FlexboxAttached, {
    props: { alignSelf: { kind: 'int', effect(group){ group.$owner.$parent?.$invalidate?.() } } },
})
Object.assign(FlexboxAttached.prototype, E)

class FlexboxLayout extends Layout {
    $arrange(){
        const direction = this.direction
        const horizontal = direction >= E.Row, reversed = direction === E.RowReverse || direction === E.ColumnReverse
        const mainGap = Math.max(0, (horizontal ? this.columnGap : this.rowGap) < 0 ? this.gap : (horizontal ? this.columnGap : this.rowGap))
        const crossGap = Math.max(0, (horizontal ? this.rowGap : this.columnGap) < 0 ? this.gap : (horizontal ? this.rowGap : this.columnGap))
        const mainId = horizontal ? Item.WIDTH : Item.HEIGHT, crossId = horizontal ? Item.HEIGHT : Item.WIDTH
        const mainLimit = this.$explicit & (horizontal ? 1 : 2) ? this.$v[mainId] : Infinity
        const crossLimit = this.$explicit & (horizontal ? 2 : 1) ? this.$v[crossId] : Infinity
        const wraps = this.wrap !== E.NoWrap
        const lines = []
        let line = null
        for(const item of this.$items()){
            const main = hints(item, horizontal, this)
            const cross = hints(item, !horizontal, this)
            if(!line || (wraps && line.main + mainGap + main.preferred > mainLimit)){
                line = { items: [], main: 0, cross: 0 }
                lines.push(line)
            }
            if(line.items.length) line.main += mainGap
            line.items.push({ item, main, cross })
            line.main += main.preferred
            line.cross = Math.max(line.cross, cross.preferred)
        }
        const naturalMain = lines.reduce((max, row) => Math.max(max, row.main), 0)
        const naturalCross = lines.reduce((sum, row) => sum + row.cross, 0) + crossGap * Math.max(0, lines.length - 1)
        this.$write(horizontal ? Item.IMPLICITWIDTH : Item.IMPLICITHEIGHT, naturalMain)
        this.$write(horizontal ? Item.IMPLICITHEIGHT : Item.IMPLICITWIDTH, naturalCross)
        if(!lines.length) return
        const mainSize = Number.isFinite(mainLimit) ? mainLimit : naturalMain
        const crossSize = Number.isFinite(crossLimit) ? crossLimit : naturalCross
        let crossPos = 0, betweenLines = 0, extraCross = 0
        if(!wraps) lines[0].cross = crossSize
        else if(this.alignContent === E.AlignStretch) extraCross = Math.max(0, crossSize - naturalCross) / lines.length
        else [crossPos, betweenLines] = distribute(CONTENT_MODE[this.alignContent], crossSize - naturalCross, lines.length)

        for(const row of lines){
            const gaps = mainGap * Math.max(0, row.items.length - 1)
            const max = row.items.reduce((sum, {main}) => sum + (main.fill ? main.max : main.preferred), 0)
            const grow = row.items.some(({main}) => main.fill)
            const sizes = grow && mainSize > row.main
                ? solve(row.items.map(({main}) => ({ ...main, stretch: 1 })), Math.min(max, mainSize - gaps))
                : row.items.map(({main}) => main.preferred)
            const [lead, between] = distribute(this.justifyContent, mainSize - gaps - sizes.reduce((a, b) => a + b, 0), sizes.length)
            const lineCross = row.cross + extraCross
            let mainPos = lead
            row.items.forEach(({item, main, cross}, i) => {
                const align = item.$v[Item.FLEXBOXLAYOUT]?.alignSelf || this.alignItems
                const crossOuter = cross.fill ? Math.max(cross.min, Math.min(lineCross, cross.max)) : cross.preferred
                const crossExtent = crossOuter - cross.before - cross.after
                const mainExtent = sizes[i] - main.before - main.after
                const crossOffset = align === E.AlignEnd ? lineCross - crossOuter : align === E.AlignCenter ? (lineCross - crossOuter) / 2 : 0
                let a = mainPos + main.before, b = crossPos + crossOffset + cross.before
                if(reversed) a = mainSize - a - mainExtent
                if(this.wrap === E.WrapReverse) b = crossSize - b - crossExtent
                const x = Math.round(a), y = Math.round(b)
                const w = Math.round(a + mainExtent) - x, h = Math.round(b + crossExtent) - y
                this.$placeItem(item, ...(horizontal ? [x, y, w, h] : [y, x, h, w]))
                mainPos += sizes[i] + mainGap + between
            })
            crossPos += lineCross + crossGap + betweenLines
        }
    }
}

const invalidate = layout => layout.$invalidate()
defineType(FlexboxLayout, {
    props: {
        direction: {kind: 'int', initial: E.Row, effect: invalidate},
        wrap: {kind: 'int', effect: invalidate},
        justifyContent: {kind: 'int', effect: invalidate},
        alignItems: {kind: 'int', initial: E.AlignStart, effect: invalidate},
        alignContent: {kind: 'int', initial: E.AlignStretch, effect: invalidate},
        gap: {kind: 'real', effect: invalidate},
        columnGap: {kind: 'real', initial: -1, effect: invalidate},
        rowGap: {kind: 'real', initial: -1, effect: invalidate},
    },
})
Object.assign(FlexboxLayout, E)
const attached = Item.$type.propByName.get('FlexboxLayout')
attached.group = FlexboxAttached
Object.defineProperty(Item.prototype, 'FlexboxLayout', {
    get(){ return this.$v[attached.id] || (this.$v[attached.id] = new FlexboxAttached(this)) },
    configurable: true,
})

module.exports = { FlexboxLayout }
