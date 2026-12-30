const viewTransitions = require('./ViewTransitions')
const engine = require('../Core/engine')
const { GroupObject } = require('../Core/QtObject')
const { defineType } = require('../Core/type')
const { createDelegate, releaseDelegate, ModelContext, modelRows, modelChanged, movedIndex } = require('../QtQml/Models/ModelContext')
const { Item, bits } = require('./Item')
const { installFlick, flickDirection, wheelScroll, externalMove, FLICK_PROPS, FLICK_SIGNALS, FLICK_ENUMS } = require('./Flickable')
const QtEnums = require('../Qt/enums')
const { SmoothedAnimation } = require('./SmoothedAnimation')

// QQuickItemViewPrivate::MovementReason: the view follows the highlight only after a new current index
const MOVE_OTHER = 0, MOVE_SET_INDEX = 1, MOVE_MOUSE = 2

// ---- GridView: delegates in the viewport and cache buffer ------------------------------------

const LEFT_TO_RIGHT = 0, TOP_TO_BOTTOM = 2

class GridViewAttached extends GroupObject {}
defineType(GridViewAttached, {
    props: {
        view: { kind: 'var', initial: null, readonly: true },
        isCurrentItem: { kind: 'bool', readonly: true },
    },
})

class GridView extends Item {
    constructor(parent = null){
        super(parent)
        this.$content = new Item(this)
        this.$entries = new Map()
        this.$rows = null
        this.$model = null
        this.$highlight = null
        this.$highlightAnimations = null
        this.$moveReason = MOVE_OTHER
        this.$internalMove = 0
        this.$zeroArea = false
        this.$v[Item.CLIP] = false
        engine.scheduleComponentComplete(this)
    }

    get contentItem(){ return this.$content }

    itemAtIndex(index){
        if(index < this.$first || index >= this.$end) return null
        return this.$entries.get(index)?.item || null
    }

    indexAt(x, y){
        const { vertical, across, along, perLine } = this.$cellGeometry()
        const cross = vertical ? x : y, main = vertical ? y : x
        if(cross < 0 || main < 0 || !(across > 0) || !(along > 0)) return -1
        let slot = Math.floor(cross / across)
        if(vertical ? this.effectiveLayoutDirection : this.verticalLayoutDirection) slot = perLine - 1 - slot
        if(slot < 0) return -1
        if(slot >= perLine) return -1
        const index = Math.floor(main / along) * perLine + slot
        return this.itemAtIndex(index) ? index : -1
    }

    itemAt(x, y){ return this.itemAtIndex(this.indexAt(x, y)) }

    $componentComplete(){
        super.$componentComplete()
        this.$sync()
        const axis = this.$alongFlow('y') ? 'y' : 'x'
        const m = require('./Flickable').margins(this, axis)
        if(m.start) this.$setContentPos(axis, -m.start)
    }

    $ensureDelegate(index){
        if(index < 0 || index >= this.$v[GridView.COUNT]) return null
        const old = this.$entries.get(index)
        if(old) return old.item
        const rows = this.$rows
        const ctx = new ModelContext(rows.row(index), index, rows.data(index))
        ctx.$view = this
        const item = createDelegate(this.$viewDelegate(), this.$content, ctx)
        if(!item) return null
        if(!item.$v[Item.Z]) item.z = 1
        this.$entries.set(index, { item, ctx: item.$delegateContext || ctx })
        item.GridView.$write(GridViewAttached.VIEW, this)
        return item
    }

    $release(entry){
        entry.item.$culled = true
        engine.markDirty(entry.item, bits.VISIBILITY)
        releaseDelegate(entry.item)
    }

    $mirrorChanged(){
        engine.emit(this, GridView.SIGNAL_effectiveLayoutDirectionChanged)
        relayout(this)
    }

    $viewDelegate(){
        return this.$v[GridView.DELEGATE] || (this.$model && this.$model.$isDelegateModel && this.$model.delegate)
    }

    $sync(){
        const model = this.$v[GridView.MODEL]
        if(model !== this.$model){
            if(this.$model && this.$model.$removeView) this.$model.$removeView(this)
            this.$model = model
            if(model && model.$addView) model.$addView(this)
        }
        for(const entry of this.$entries.values()) this.$release(entry)
        this.$entries.clear()
        this.$rows = modelRows(model)
        const count = this.$viewDelegate() ? this.$rows.count : 0
        this.$write(GridView.COUNT, count)
        this.$modelUpdating = true
        this.$moveReason = MOVE_SET_INDEX
        try {
            const current = this.$v[GridView.CURRENTINDEX]
            this.$write(GridView.CURRENTINDEX, count ? Math.max(0, Math.min(current, count - 1)) : -1)
            this.$layout()
            viewTransitions.populate(this)
            this.$resetHighlightPosition()
            this.$trackedPositionChanged()
        } finally {
            this.$modelUpdating = false
            this.$moveReason = MOVE_OTHER
        }
    }

    $modelChanged(kind, index, count, roles = null, to = -1){
        if(!(this.$f & engine.COMPLETED) || !this.$viewDelegate()) return
        this.$rows = modelRows(this.$model)
        if(kind === 'change'){
            for(const [row, { ctx }] of this.$entries){
                if(row < index || row >= index + count) continue
                ctx.$row = this.$rows.row(row)
                ctx.$write(ModelContext.MODELDATA, this.$rows.data(row))
                ctx.$rowChanged(roles)
            }
            return
        }
        if(kind !== 'insert' && kind !== 'remove' && kind !== 'move'){
            this.$sync()
            return
        }
        const remap = (row) => {
            if(row < 0) return row
            if(kind === 'move') return movedIndex(row, index, to, count)
            if(kind === 'insert') return row >= index ? row + count : row
            if(row >= index + count) return row - count
            return row >= index ? -1 : row
        }
        viewTransitions.beforeChange(this, kind, index, count)
        const entries = new Map()
        for(const [row, entry] of this.$entries){
            const next = remap(row)
            if(next < 0){
                if(!viewTransitions.remove(this, entry.item)) this.$release(entry)
            }
            else entries.set(next, entry)
        }
        this.$entries = entries
        for(const [row, { ctx }] of entries) ctx.$write(ModelContext.INDEX, row)
        const current = this.$v[GridView.CURRENTINDEX]
        const length = this.$rows.count
        const next = remap(current)
        this.$write(GridView.COUNT, length)
        this.$modelUpdating = true
        try {
            this.$write(GridView.CURRENTINDEX, next < 0 && length ? Math.min(current < 0 ? 0 : index, length - 1) : next)
            this.$layout()
            viewTransitions.afterChange(this)
        } finally {
            this.$modelUpdating = false
        }
    }

    // ---- the Flickable side (QQuickFlickable bounds of the content; QQuickGridView flicks along its flow) ----

    $flickBounds(axis){
        let content = axis === 'x' ? this.$v[GridView.CONTENTWIDTH] : this.$v[GridView.CONTENTHEIGHT]
        let size = axis === 'x' ? this.$v[Item.WIDTH] : this.$v[Item.HEIGHT]
        const min = this.$alongFlow(axis) ? -(this.$headerExtent || 0) : 0
        return { min, max: Math.max(min, min + content - size) }
    }

    $flickAxis(axis){
        let content = axis === 'x' ? this.$v[GridView.CONTENTWIDTH] : this.$v[GridView.CONTENTHEIGHT]
        return flickDirection(this.$v[GridView.FLICKABLEDIRECTION], content, axis === 'x' ? this.$v[Item.WIDTH] : this.$v[Item.HEIGHT], axis)
    }

    $contentPos(axis){ return this.$v[axis === 'x' ? GridView.CONTENTX : GridView.CONTENTY] }

    // the flick engine moves the view: QQuickItemView::viewportMoved takes it for a move of the mouse while flicking
    $setContentPos(axis, value){
        let s = this.$fs
        if(s && (s.pressed || s.moving || s.dragging || s.x.flicking || s.y.flicking)) this.$moveReason = MOVE_MOUSE
        this.$internalMove++
        try {
            if(axis === 'x') this.contentX = value
            else this.contentY = value
        } finally {
            this.$internalMove--
        }
    }

    // QQuickItemView::setContentX / setContentY: positioning the view by hand overrides the movement state
    $assign(id, value){
        if((id === GridView.CONTENTX || id === GridView.CONTENTY) && !this.$internalMove) this.$moveReason = MOVE_OTHER
        super.$assign(id, value)
    }

    $alongFlow(axis){ return (axis === 'y') === (this.$v[GridView.FLOW] === LEFT_TO_RIGHT) }

    // QQuickGridViewPrivate::fixup with snapMode: the start of the view on a row (SnapOneRow: one row from the press)
    $fixupTarget(axis, target, state){
        let snap = this.$v[GridView.SNAPMODE]
        if(!snap || !this.$alongFlow(axis)) return target
        let row = axis === 'y' ? this.$v[GridView.CELLHEIGHT] : this.$v[GridView.CELLWIDTH]
        let b = this.$flickBounds(axis)
        let index = Math.round(target / row)
        if(snap === 2 && state){
            let from = Math.round(state.pressPos / row)
            index = Math.max(from - 1, Math.min(from + 1, index))
        }
        return Math.max(b.min, Math.min(b.max, index * row))
    }

    $flickTarget(axis, target, velocity, state){
        let snap = this.$v[GridView.SNAPMODE]
        if(!snap || !this.$alongFlow(axis)) return target
        if(snap === 2){
            let row = axis === 'y' ? this.$v[GridView.CELLHEIGHT] : this.$v[GridView.CELLWIDTH]
            let b = this.$flickBounds(axis)
            let from = Math.round(state.pressPos / row)
            return Math.max(b.min, Math.min(b.max, (from + (velocity > 0 ? 1 : -1)) * row))
        }
        return this.$fixupTarget(axis, target, null)
    }

    $columns(){
        const vertical = this.$v[GridView.FLOW] === LEFT_TO_RIGHT
        const cell = this.$v[vertical ? GridView.CELLWIDTH : GridView.CELLHEIGHT]
        const span = this.$v[vertical ? Item.WIDTH : Item.HEIGHT]
        return cell > 0 ? Math.max(1, Math.floor(span / cell)) : 1
    }

    $setCurrent(index){ this.currentIndex = index }

    // QQuickGridView::moveCurrentIndexUp, Down, Left, Right (keyNavigationWraps goes round)
    moveCurrentIndexUp(){
        let count = this.$v[GridView.COUNT], current = this.$v[GridView.CURRENTINDEX], wrap = this.$v[GridView.KEYNAVIGATIONWRAPS]
        if(!count) return
        let step = this.$v[GridView.FLOW] === LEFT_TO_RIGHT ? this.$columns() : 1
        if(current >= step || wrap){
            let index = current - step
            this.$setCurrent(index >= 0 && index < count ? index : count - 1)
        }
    }

    moveCurrentIndexDown(){
        let count = this.$v[GridView.COUNT], current = this.$v[GridView.CURRENTINDEX], wrap = this.$v[GridView.KEYNAVIGATIONWRAPS]
        if(!count) return
        let step = this.$v[GridView.FLOW] === LEFT_TO_RIGHT ? this.$columns() : 1
        if(current < count - step || wrap){
            let index = current + step
            this.$setCurrent(index >= 0 && index < count ? index : 0)
        }
    }

    moveCurrentIndexLeft(){
        let count = this.$v[GridView.COUNT], current = this.$v[GridView.CURRENTINDEX], wrap = this.$v[GridView.KEYNAVIGATIONWRAPS]
        if(!count) return
        let step = this.$v[GridView.FLOW] === LEFT_TO_RIGHT ? 1 : this.$columns()
        if(current >= step || (step === 1 && current > 0) || wrap){
            let index = current - step
            this.$setCurrent(index >= 0 && index < count ? index : count - 1)
        }
    }

    moveCurrentIndexRight(){
        let count = this.$v[GridView.COUNT], current = this.$v[GridView.CURRENTINDEX], wrap = this.$v[GridView.KEYNAVIGATIONWRAPS]
        if(!count) return
        let step = this.$v[GridView.FLOW] === LEFT_TO_RIGHT ? 1 : this.$columns()
        if(current < count - step || wrap){
            let index = current + step
            this.$setCurrent(index >= 0 && index < count ? index : 0)
        }
    }

    // QQuickGridView::keyPressEvent
    $keyEvent(event, kind){
        if(kind !== 'pressed' || !this.$v[GridView.COUNT]) return 0
        let enabled = this.$keyNavigationSet ? this.$v[GridView.KEYNAVIGATIONENABLED] : this.$v[GridView.INTERACTIVE]
        if(!enabled) return 0
        let old = this.$v[GridView.CURRENTINDEX]
        switch(event.key){
            case QtEnums.Key_Up: this.moveCurrentIndexUp(); break
            case QtEnums.Key_Down: this.moveCurrentIndexDown(); break
            case QtEnums.Key_Left: this.moveCurrentIndexLeft(); break
            case QtEnums.Key_Right: this.moveCurrentIndexRight(); break
            default: return 0
        }
        return old !== this.$v[GridView.CURRENTINDEX] || this.$v[GridView.KEYNAVIGATIONWRAPS] ? 1 : 0
    }

    // QQuickItemViewPrivate::updateCurrent: the new current item takes the focus, then the highlight
    $updateCurrent(){
        let index = this.$v[GridView.CURRENTINDEX]
        let item = this.$entries.get(index)?.item || null
        const previous = this.$v[GridView.CURRENTITEM]
        if(item !== previous){
            if(previous) previous.GridView.$write(GridViewAttached.ISCURRENTITEM, false)
            if(item){
                item.GridView.$write(GridViewAttached.ISCURRENTITEM, true)
                item.$setFocus(true)
            }
            this.$write(GridView.CURRENTITEM, item)
        }
        this.$updateHighlight()
    }

    // QQuickGridViewPrivate::createHighlight / updateHighlight: the highlight (an empty item without a highlight
    // component) takes the current item's size and moves to it by two SmoothedAnimations of highlightMoveDuration;
    // then updateTrackedItem
    $updateHighlight(){
        let component = this.$v[GridView.HIGHLIGHT]
        let current = this.$v[GridView.CURRENTITEM]
        if(this.$highlight && (this.$highlight.$component !== component || !current)){
            this.$stopHighlightAnimations()
            this.$highlight.$releaseLater()
            this.$highlight = null
            this.$write(GridView.HIGHLIGHTITEM, null)
        }
        if(!current) return
        let follows = this.$v[GridView.HIGHLIGHTFOLLOWSCURRENTITEM]
        if(!this.$highlight){
            let highlight = component ? component.createObject(this.$content, null, null) : new Item(this.$content)
            if(!highlight) return
            highlight.$component = component
            this.$highlight = highlight
            for(let signal of [Item.SIGNAL_xChanged, Item.SIGNAL_yChanged, Item.SIGNAL_widthChanged, Item.SIGNAL_heightChanged]){
                engine.connect(highlight, signal, () => { if(this.$highlight === highlight) this.$trackedPositionChanged() })
            }
            if(follows) this.$resetHighlightPosition()
            this.$write(GridView.HIGHLIGHTITEM, highlight)
        }
        if(follows){
            let h = this.$highlight
            h.width = current.$v[Item.WIDTH]
            h.height = current.$v[Item.HEIGHT]
            this.$animateHighlight('x', current.$v[Item.X])
            this.$animateHighlight('y', current.$v[Item.Y])
        }
        this.$trackedPositionChanged()
    }

    $animateHighlight(property, to){
        let animations = this.$highlightAnimations || (this.$highlightAnimations = {})
        let animation = animations[property]
        let highlight = this.$highlight
        if(animation && animation.running && animation.to === to && animation.target === highlight) return
        if(highlight[property] === to){
            if(animation && animation.running) animation.stop()
            return
        }
        if(!animation) animation = animations[property] = new SmoothedAnimation(null)
        if(animation.target !== highlight) animation.target = highlight
        animation.property = property
        animation.duration = this.$v[GridView.HIGHLIGHTMOVEDURATION]
        animation.to = to
        animation.restart()
    }

    $stopHighlightAnimations(){
        let animations = this.$highlightAnimations
        if(animations) for(let key in animations) animations[key].stop()
    }

    // QQuickGridViewPrivate::resetHighlightPosition
    $resetHighlightPosition(){
        let highlight = this.$highlight, current = this.$v[GridView.CURRENTITEM]
        if(!highlight || !current) return
        this.$stopHighlightAnimations()
        highlight.$write(Item.X, current.$v[Item.X])
        highlight.$write(Item.Y, current.$v[Item.Y])
    }

    // QQuickItemView::trackedPositionChanged: after a new current index the view follows the highlight along the flow,
    // so the highlight and the current item show (rows of cellHeight with LeftToRight, columns of cellWidth else)
    $trackedPositionChanged(){
        let highlight = this.$highlight
        let current = this.$v[GridView.CURRENTITEM]
        if(!highlight || !current || this.$moveReason !== MOVE_SET_INDEX || !this.$v[GridView.HIGHLIGHTFOLLOWSCURRENTITEM]) return
        let axis = this.$v[GridView.FLOW] === LEFT_TO_RIGHT ? 'y' : 'x'
        let id = axis === 'y' ? Item.Y : Item.X
        let cell = axis === 'y' ? this.$v[GridView.CELLHEIGHT] : this.$v[GridView.CELLWIDTH]
        let size = axis === 'y' ? this.$v[Item.HEIGHT] : this.$v[Item.WIDTH]
        let trackedPos = highlight.$v[id], trackedEndPos = trackedPos + cell, trackedSize = cell
        let toItemPos = current.$v[id], toItemEndPos = toItemPos + cell
        let viewPos = this.$contentPos(axis)
        let pos = viewPos
        if(trackedEndPos >= viewPos + size && toItemEndPos >= viewPos + size){
            if(trackedEndPos <= toItemEndPos){
                pos = trackedEndPos - size
                if(trackedSize > size) pos = trackedPos
            } else {
                pos = toItemEndPos - size
                if(cell > size) pos = toItemPos
            }
        }
        if(trackedPos < pos && toItemPos < pos) pos = Math.max(trackedPos, toItemPos)
        if(this.highlightRangeMode){
            const low = this.preferredHighlightBegin, high = this.preferredHighlightEnd
            pos = toItemPos < viewPos + low ? toItemPos - low :
                toItemEndPos > viewPos + high ? toItemEndPos - high : viewPos
            if(this.highlightRangeMode === GridView.ApplyRange){
                let bounds = this.$flickBounds(axis)
                pos = Math.min(bounds.max, Math.max(bounds.min, pos))
            }
        }
        if(pos === viewPos) return
        this.$internalMove++
        try {
            if(axis === 'x') this.contentX = pos
            else this.contentY = pos
        } finally {
            this.$internalMove--
        }
    }

    $updateBeginningEnd(){
        for(let axis of ['x', 'y']){
            let b = this.$flickBounds(axis)
            let pos = this.$contentPos(axis)
            this.$write(axis === 'x' ? GridView.ATXBEGINNING : GridView.ATYBEGINNING, pos <= b.min)
            this.$write(axis === 'x' ? GridView.ATXEND : GridView.ATYEND, pos >= b.max)
        }
        this.$updateVisibleArea()
    }

    $cellGeometry(){
        const vertical = this.$v[GridView.FLOW] === LEFT_TO_RIGHT
        const cw = this.$v[GridView.CELLWIDTH], ch = this.$v[GridView.CELLHEIGHT]
        return { vertical, cw, ch, perLine: this.$columns(), across: vertical ? cw : ch, along: vertical ? ch : cw }
    }

    $refill(geometry = this.$cellGeometry()){
        const { vertical, cw, ch, perLine, along } = geometry
        const count = this.$v[GridView.COUNT]
        const current = this.$v[GridView.CURRENTINDEX]
        const zeroArea = this.$v[Item.WIDTH] === 0 && this.$v[Item.HEIGHT] === 0
        // Qt keeps the initial current delegate outside the visible range of a zero-area
        // view, then creates the visible range separately when the view gets a size.
        if(this.$zeroArea && !zeroArea){
            const entry = this.$entries.get(current)
            if(entry){ this.$entries.delete(current); this.$release(entry) }
        }
        this.$zeroArea = zeroArea
        const position = this.$contentPos(vertical ? 'y' : 'x')
        const start = position - this.displayMarginBeginning
        const end = position + this.$v[vertical ? Item.HEIGHT : Item.WIDTH] + this.displayMarginEnd
        const buffer = Math.max(0, this.$v[GridView.CACHEBUFFER])
        this.$first = 0
        this.$end = Math.min(count, perLine)
        if(along > 0){
            const from = start - buffer, to = end + buffer
            // Qt's refill includes part of the neighbouring row. The threshold
            // varies by column, so the first and last rows can be incomplete.
            const firstLine = Math.max(0, Math.floor(from / along))
            const lastLine = Math.max(0, Math.floor(to / along))
            const before = (from - firstLine * along + 1) * (perLine + 1) / along
            const after = perLine - ((lastLine + 1) * along - to) * (perLine + 1) / along
            const leading = Math.max(0, perLine - Math.max(1, Math.ceil(before)) + 1)
            const trailing = Math.max(0, Math.floor(after) + 1)
            this.$first = Math.min(count, Math.max(0, firstLine * perLine - leading))
            this.$end = Math.max(this.$first, Math.min(count, (lastLine + 1) * perLine + trailing))
        }
        // A zero-area GridView can still keep its current item alive, but it has no
        // items in its visible range (itemAtIndex must return null for that item).
        if(zeroArea) this.$first = this.$end = 0
        for(const [index, entry] of this.$entries){
            if(index < count && (index === current || (index >= this.$first && index < this.$end))) continue
            this.$entries.delete(index)
            this.$release(entry)
        }
        for(let index = this.$first; index < this.$end; index++) this.$ensureDelegate(index)
        this.$ensureDelegate(current)
        for(const [index, { item }] of this.$entries){
            const line = Math.floor(index / perLine)
            const reversed = vertical ? this.effectiveLayoutDirection : this.verticalLayoutDirection
            const slot = reversed ? perLine - 1 - index % perLine : index % perLine
            item.$place(Item.X, (vertical ? slot : line) * cw)
            item.$place(Item.Y, (vertical ? line : slot) * ch)
            const culled = line * along > end || (line + 1) * along < start
            if(item.$culled !== culled){
                item.$culled = culled
                engine.markDirty(item, bits.VISIBILITY)
            }
        }
        this.$updateCurrent()
    }

    $edge(component, id, vertical, offset){
        let item = this.$v[id]
        if(item && item.$gridComponent !== component){
            item.$releaseLater(true, true)
            item = null
        }
        if(component && !item){
            item = component.createObject(this.$content)
            if(item) item.$gridComponent = component
        }
        this.$write(id, item)
        if(!item) return 0
        const extent = vertical ? item.height : item.width
        item.$place(vertical ? Item.X : Item.Y, 0)
        item.$place(vertical ? Item.Y : Item.X, offset === null ? -extent : offset)
        return extent
    }

    // the size along the flow; across it the content item has the contentWidth (contentHeight) set, or follows the view
    // when it is -1, as a Flickable's (QQuickFlickable::setContentWidth)
    $syncContentItem(){
        let content = this.$content
        if(!content) return
        let width = this.$v[GridView.CONTENTWIDTH], height = this.$v[GridView.CONTENTHEIGHT]
        content.$write(Item.WIDTH, width < 0 ? this.$v[Item.WIDTH] : width)
        content.$write(Item.HEIGHT, height < 0 ? this.$v[Item.HEIGHT] : height)
    }

    $layout(){
        const geometry = this.$cellGeometry()
        const { vertical, cw, ch, perLine } = geometry
        const lines = Math.ceil(this.$v[GridView.COUNT] / perLine)
        const body = lines * (vertical ? ch : cw)
        const previous = this.$headerExtent || 0
        this.$headerExtent = this.$edge(this.header, GridView.HEADERITEM, vertical, null)
        const extent = body + this.$headerExtent + this.$edge(this.footer, GridView.FOOTERITEM, vertical, body)
        this.$write(vertical ? GridView.CONTENTHEIGHT : GridView.CONTENTWIDTH, extent)
        if(previous !== this.$headerExtent && this.$contentPos(vertical ? 'y' : 'x') === -previous) this.positionViewAtBeginning()
        this.$syncContentItem()
        this.$refill(geometry)
        this.$updateBeginningEnd()
    }

    // QQuickItemView::updatePolish: a new cell size or size of the view is laid out once, with the frame
    $polish(){
        this.$layout()
    }

    positionViewAtIndex(index, mode = GridView.Beginning){
        if(!Number.isInteger(index) || index < 0 || index >= this.count) return
        const { vertical, along, perLine } = this.$cellGeometry()
        const axis = vertical ? 'y' : 'x'
        const size = vertical ? this.height : this.width
        const start = Math.floor(index / perLine) * along
        const pos = this.$contentPos(axis)
        let target = start
        switch(mode){
            case GridView.Center: target -= (size - along) / 2; break
            case GridView.End: target -= size - along; break
            case GridView.SnapPosition: target -= this.preferredHighlightBegin; break
            case GridView.Visible:
                if(start < pos + size && start + along > pos) return
                if(start >= pos + size) target -= size - along
                break
            case GridView.Contain:
                if(start >= pos && start + along <= pos + size) return
                if(start > pos && along < size) target -= size - along
                break
        }
        let bounds = this.$flickBounds(axis)
        this.$setContentPos(axis, Math.max(bounds.min, Math.min(bounds.max, target)))
    }

    positionViewAtBeginning(){
        let axis = this.$alongFlow('y') ? 'y' : 'x'
        this.$setContentPos(axis, this.$flickBounds(axis).min)
    }
    positionViewAtEnd(){
        let axis = this.$v[GridView.FLOW] === LEFT_TO_RIGHT ? 'y' : 'x'
        this.$setContentPos(axis, this.$flickBounds(axis).max)
    }
    forceLayout(){ this.$layout() }

    $wheel(x, y, angleDelta, pixelDelta, buttons, modifiers, fromBrowser){
        if(!this.$v[GridView.INTERACTIVE]) return false
        return wheelScroll(this, angleDelta, pixelDelta, fromBrowser)
    }

    $write(id, value){
        let old = this.$v[id]
        if(id === GridView.CURRENTINDEX && value !== old && this.$entries && !this.$modelUpdating && this.$f & engine.COMPLETED) this.$moveReason = MOVE_SET_INDEX
        if(id === GridView.KEYNAVIGATIONENABLED) this.$keyNavigationSet = true
        if(id === GridView.FLICKABLEDIRECTION && !this.$settingDirection) this.$flickDirectionSet = true
        super.$write(id, value)
        if((id === Item.WIDTH || id === Item.HEIGHT) && this.$entries) engine.queuePolish(this)
        if(id === GridView.CURRENTINDEX && old !== this.$v[id] && this.$rows && !this.$modelUpdating) this.$refill()
    }

    $disposeNative(){
        if(this.$model && this.$model.$removeView) this.$model.$removeView(this)
        this.$stopHighlightAnimations()
        super.$disposeNative()
    }
}
installFlick(GridView)

const regrid = (view) => { if(view.$f & engine.COMPLETED) view.$sync() }
const modelSet = (view, value, old) => { if(modelChanged(view, value, old)) regrid(view) }
const relayout = (view) => { if(view.$entries) engine.queuePolish(view) }
const scrolled = (view) => {
    view.$content.$write(Item.X, -view.$v[GridView.CONTENTX])
    view.$content.$write(Item.Y, -view.$v[GridView.CONTENTY])
    if(view.$rows) view.$refill()
    view.$updateBeginningEnd()
}
// QQuickGridView::setFlow: it flicks along the flow unless the direction was set
// QQuickGridView::setFlow: the size across the new flow follows the view again
const flowChanged = (view) => {
    view.$write(view.$v[GridView.FLOW] === LEFT_TO_RIGHT ? GridView.CONTENTWIDTH : GridView.CONTENTHEIGHT, -1)
    if(!view.$flickDirectionSet){
        view.$settingDirection = true
        view.$write(GridView.FLICKABLEDIRECTION, view.$v[GridView.FLOW] === LEFT_TO_RIGHT ? 2 : 1)
        view.$settingDirection = false
    }
    relayout(view)
}
GridView.prototype.$isFocusScope = true

defineType(GridView, {
    props: Object.assign({}, FLICK_PROPS, viewTransitions.properties, {
        model: { kind: 'var', effect: modelSet },
        delegate: { kind: 'component', effect: regrid },
        count: { kind: 'int', readonly: true },
        cellWidth: { kind: 'real', initial: 100, effect: relayout },
        cellHeight: { kind: 'real', initial: 100, effect: relayout },
        flow: { kind: 'int', effect: flowChanged },
        currentIndex: { kind: 'int', initial: -1 },
        currentItem: { kind: 'var', initial: null, readonly: true },
        contentX: { kind: 'real', effect: scrolled, set(value){ externalMove(this, 'x'); this.$assign(GridView.CONTENTX, value) } },
        contentY: { kind: 'real', effect: scrolled, set(value){ externalMove(this, 'y'); this.$assign(GridView.CONTENTY, value) } },
        contentWidth: { kind: 'real', initial: -1, effect: (view) => view.$syncContentItem() },
        contentHeight: { kind: 'real', initial: -1, effect: (view) => view.$syncContentItem() },
        flickableDirection: { kind: 'int', initial: 2 },
        keyNavigationWraps: 'bool',
        highlightItem: { kind: 'var', readonly: true },
        atYBeginning: { kind: 'bool', initial: true, readonly: true },
        atYEnd: { kind: 'bool', initial: true, readonly: true },
        atXBeginning: { kind: 'bool', initial: true, readonly: true },
        atXEnd: { kind: 'bool', initial: true, readonly: true },
        originX: { kind: 'real', readonly: true },
        originY: { kind: 'real', readonly: true },
        snapMode: 'int',
        layoutDirection: { kind: 'int', effect: view => view.$mirrorChanged() },
        effectiveLayoutDirection: { kind: 'int', readonly: true, get(){
            engine.track(this, GridView.SIGNAL_effectiveLayoutDirectionChanged)
            return this.$v[GridView.LAYOUTDIRECTION] ^ Number(require('./LayoutMirroring').mirrored(this))
        } },
        verticalLayoutDirection: { kind: 'int', effect: relayout },
        highlightRangeMode: 'int',
        preferredHighlightBegin: 'real',
        preferredHighlightEnd: 'real',
        header: { kind: 'component', effect: relayout },
        footer: { kind: 'component', effect: relayout },
        headerItem: { kind: 'var', readonly: true, initial: null },
        footerItem: { kind: 'var', readonly: true, initial: null },
        displayMarginBeginning: { kind: 'int', effect: relayout },
        displayMarginEnd: { kind: 'int', effect: relayout },
        cacheBuffer: { kind: 'int', initial: 320, effect: relayout },
        keyNavigationEnabled: { kind: 'bool', initial: true },
        highlight: { kind: 'component', effect: (view) => { if(view.$entries) view.$updateHighlight() } },
        highlightFollowsCurrentItem: { kind: 'bool', initial: true },
        highlightMoveDuration: { kind: 'int', initial: 150 },
        reuseItems: 'bool',
    }),
    signals: FLICK_SIGNALS,
})
const ENUMS = { ...FLICK_ENUMS, NoHighlightRange: 0, ApplyRange: 1, StrictlyEnforceRange: 2, TopToBottom: 0, BottomToTop: 1, Beginning: 0, Center: 1, End: 2, Visible: 3, Contain: 4, SnapPosition: 5, FlowLeftToRight: LEFT_TO_RIGHT, FlowTopToBottom: TOP_TO_BOTTOM, NoSnap: 0, SnapToRow: 1, SnapOneRow: 2 }
Object.assign(GridView, ENUMS)
Object.assign(GridViewAttached.prototype, ENUMS)
const attached = Item.$type.propByName.get('GridView')
attached.group = GridViewAttached
Object.defineProperty(Item.prototype, 'GridView', {
    get(){
        let group = this.$v[attached.id]
        if(!group){
            this.$v[attached.id] = group = new GridViewAttached(this)
            const parent = this.$parent
            const view = parent?.$parent
            if(view instanceof GridView && view.$content === parent) group.$write(GridViewAttached.VIEW, view)
        }
        return group
    },
    configurable: true,
})

module.exports = { GridView }
