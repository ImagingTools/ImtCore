const engine = require('../Core/engine')
const { defineType } = require('../Core/type')
const { GroupObject } = require('../Core/QtObject')
const { bits } = require('./Item')
const { Image } = require('./Image')

const update = item => engine.markDirty(item, bits.STYLE)
class ScaleGrid extends GroupObject {}
const edge = { kind: 'int', effect: grid => update(grid.$owner) }
defineType(ScaleGrid, { props: { left: edge, top: edge, right: edge, bottom: edge } })

const modes = ['stretch', 'repeat', 'round']
class BorderImage extends Image {
    $paint(dirty){
        super.$paint(dirty)
        if(!(dirty & bits.STYLE) || !this.$dom) return
        const style = this.$dom.style
        const border = this.border
        const slices = [border.top, border.right, border.bottom, border.left].map(value => Math.max(0, value))
        style.borderImageSource = style.backgroundImage || 'none'
        style.backgroundImage = 'none'
        style.borderImageSlice = slices.join(' ') + ' fill'
        style.borderImageWidth = slices.map(value => value + 'px').join(' ')
        style.borderImageRepeat = modes[this.horizontalTileMode] + ' ' + modes[this.verticalTileMode]
    }
}
defineType(BorderImage, {
    props: { border: { group: ScaleGrid }, horizontalTileMode: { kind: 'int', effect: update },
        verticalTileMode: { kind: 'int', effect: update } },
})
Object.assign(BorderImage, { Stretch: 0, Repeat: 1, Round: 2 })
module.exports = { BorderImage }
